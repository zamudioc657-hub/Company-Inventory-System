#include "ChatRepository.h"

#include <ctime>
#include <algorithm>

#include "../core/Util.h"

namespace {

// "YYYY-MM-DD HH:MM:SS" of 90 seconds ago, the same format the timestamps are stored in
std::string onlineSince() {
    std::time_t t = std::time(nullptr) - 90;
    char buf[20];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return buf;
}

// the messages of one conversation as seen by "me", without those "me" removed for themself
std::string conversation(long long me, long long peer, Params& p) {
    const std::string visible = "AND NOT EXISTS (SELECT 1 FROM chat_hidden h WHERE h.message_id = m.id AND h.user_id = ?) ";
    if (peer == 0) {
        p.push_back(me);
        return "m.recipient_id IS NULL AND m.group_id IS NULL " + visible;
    }
    if (peer < 0) {
        p.insert(p.end(), {-peer, me});
        return "m.group_id = ? " + visible;
    }
    p.insert(p.end(), {me, peer, peer, me, me});
    return "((m.sender_id = ? AND m.recipient_id = ?) OR (m.sender_id = ? AND m.recipient_id = ?)) " + visible;
}

const char* kUserSelect =
    "SELECT u.id, u.full_name, u.photo, u.email, u.phone, u.description, u.last_seen, u.signed_out, r.name AS role "
    "FROM users u JOIN roles r ON r.id = u.role_id ";

ChatPeer userFrom(const Row& r) {
    ChatPeer c;
    c.id = r.i64("id");
    c.name = r.str("full_name");
    c.photo = r.str("photo");
    c.email = r.str("email");
    c.phone = r.str("phone");
    c.description = r.str("description");
    c.role = r.str("role");
    c.lastSeen = r.str("last_seen");
    c.online = r.i64("signed_out") == 0 && c.lastSeen >= onlineSince();
    return c;
}

ChatPeer groupFrom(const Row& r) {
    ChatPeer c;
    c.id = -r.i64("id");
    c.name = r.str("name");
    c.photo = r.str("photo");
    c.createdBy = r.i64("created_by");
    c.role = "Group chat";
    return c;
}

void ensurePrefs(Database& db, long long me, long long peer) {
    if (db.scalarInt("SELECT COUNT(*) AS v FROM chat_prefs WHERE user_id = ? AND peer_id = ?", {me, peer}) == 0)
        db.execute("INSERT INTO chat_prefs (user_id, peer_id) VALUES (?, ?)", {me, peer});
}

}  // namespace

bool ChatRepository::activeUser(long long id) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM users WHERE id = ? AND status = 'active'", {id}) > 0;
}

void ChatRepository::touch(long long userId, const std::string& now) {
    // Serialized by ApiContext::dbMutex. Keep the interval below the 20s presence poll.
    const auto tick = std::chrono::steady_clock::now();
    auto previous = lastTouch_.find(userId);
    if (previous != lastTouch_.end() && tick - previous->second < std::chrono::seconds(10)) return;
    db_.execute("UPDATE users SET last_seen = ?, signed_out = 0 WHERE id = ?", {now, userId});
    lastTouch_[userId] = tick;
}

void ChatRepository::signedOut(long long userId, const std::string& now) {
    lastTouch_.erase(userId);
    db_.execute("UPDATE users SET last_seen = ?, signed_out = 1 WHERE id = ?", {now, userId});
}

std::vector<ChatPeer> ChatRepository::users(long long exceptId) {
    std::vector<ChatPeer> out;
    for (const auto& r : db_.query(std::string(kUserSelect) + "WHERE u.status = 'active' AND u.id <> ? ORDER BY u.full_name",
                                   {exceptId}))
        out.push_back(userFrom(r));
    return out;
}

std::optional<ChatPeer> ChatRepository::profile(long long id) {
    auto rows = db_.query(std::string(kUserSelect) + "WHERE u.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return userFrom(rows.front());
}

void ChatRepository::updateProfile(long long userId, const std::string& fullName, const std::string& email,
                                   const std::string& phone, const std::string& description) {
    db_.execute("UPDATE users SET full_name = ?, email = ?, phone = ?, description = ? WHERE id = ?", {fullName, email, phone, description, userId});
}

void ChatRepository::setPhoto(long long userId, const std::string& path) {
    db_.execute("UPDATE users SET photo = ? WHERE id = ?", {path, userId});
}

bool ChatRepository::inEveryone(long long userId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM chat_group_removed WHERE user_id = ?", {userId}) == 0;
}

void ChatRepository::setInEveryone(long long userId, bool member) {
    db_.execute("DELETE FROM chat_group_removed WHERE user_id = ?", {userId});
    if (!member) db_.execute("INSERT INTO chat_group_removed (user_id) VALUES (?)", {userId});
}

long long ChatRepository::createGroup(const std::string& name, long long createdBy, const std::string& now) {
    db_.execute("INSERT INTO chat_groups (name, created_by, created_at) VALUES (?, ?, ?)", {name, createdBy, now});
    return db_.lastInsertId();
}

std::optional<ChatPeer> ChatRepository::group(long long groupId) {
    auto rows = db_.query("SELECT id, name, photo, created_by FROM chat_groups WHERE id = ?", {groupId});
    if (rows.empty()) return std::nullopt;
    return groupFrom(rows.front());
}

std::vector<ChatPeer> ChatRepository::groupsOf(long long userId) {
    std::vector<ChatPeer> out;
    for (const auto& r : db_.query("SELECT g.id, g.name, g.photo, g.created_by FROM chat_groups g "
                                   "JOIN chat_group_members x ON x.group_id = g.id WHERE x.user_id = ? ORDER BY g.name",
                                   {userId}))
        out.push_back(groupFrom(r));
    return out;
}

bool ChatRepository::inGroup(long long groupId, long long userId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM chat_group_members WHERE group_id = ? AND user_id = ?", {groupId, userId}) > 0;
}

std::vector<long long> ChatRepository::groupMembers(long long groupId) {
    std::vector<long long> out;
    for (const auto& r : db_.query("SELECT x.user_id FROM chat_group_members x JOIN users u ON u.id = x.user_id "
                                   "WHERE x.group_id = ? ORDER BY u.full_name",
                                   {groupId}))
        out.push_back(r.i64("user_id"));
    return out;
}

void ChatRepository::setGroupMember(long long groupId, long long userId, bool member) {
    db_.execute("DELETE FROM chat_group_members WHERE group_id = ? AND user_id = ?", {groupId, userId});
    if (member) db_.execute("INSERT INTO chat_group_members (group_id, user_id) VALUES (?, ?)", {groupId, userId});
}

void ChatRepository::setGroupName(long long groupId, const std::string& name) {
    db_.execute("UPDATE chat_groups SET name = ? WHERE id = ?", {name, groupId});
}

void ChatRepository::setGroupPhoto(long long groupId, const std::string& path) {
    db_.execute("UPDATE chat_groups SET photo = ? WHERE id = ?", {path, groupId});
}

std::vector<ChatMessage> ChatRepository::select(const std::string& where, const Params& params, const std::string& order) {
    std::vector<ChatMessage> out;
    for (const auto& r : db_.query(
             "SELECT m.id, m.sender_id, m.recipient_id, m.group_id, m.body, m.created_at, m.edited_at, m.edit_count, "
             "m.is_system, u.full_name AS sender, u.photo AS sender_photo, "
             "(SELECT COUNT(*) FROM chat_pins pp WHERE pp.message_id = m.id) AS pins, m.reply_to, m.forwarded, m.removed_at, "
             "(SELECT ru.full_name FROM chat_messages q JOIN users ru ON ru.id = q.sender_id WHERE q.id = m.reply_to) AS reply_sender, "
             "(SELECT CASE WHEN q.removed_at IS NULL THEN q.body ELSE 'Message removed' END FROM chat_messages q WHERE q.id = m.reply_to) AS reply_body "
             "FROM chat_messages m JOIN users u ON u.id = m.sender_id WHERE " + where + order,
             params)) {
        ChatMessage m;
        m.id = r.i64("id");
        m.senderId = r.i64("sender_id");
        m.recipientId = r.i64("recipient_id");
        m.groupId = r.i64("group_id");
        m.senderName = r.str("sender");
        m.senderPhoto = r.str("sender_photo");
        m.body = r.str("body");
        m.createdAt = r.str("created_at");
        m.editedAt = r.str("edited_at");
        m.editCount = r.i64("edit_count");
        m.system = r.i64("is_system") != 0;
        m.pinned = r.i64("pins") > 0;
        m.replyTo = r.i64("reply_to");
        m.replySender = r.str("reply_sender");
        m.replyBody = r.str("reply_body");
        m.forwarded = r.i64("forwarded") != 0;
        m.removed = !r.str("removed_at").empty();
        out.push_back(m);
    }
    // Fetch attachments only for visible rows. Bound the number of SQL parameters
    // even for older clients requesting a large catch-up batch.
    for (size_t start = 0; start < out.size(); start += 200) {
        std::map<long long, ChatMessage*> visible;
        Params ids;
        std::string slots;
        for (size_t i = start; i < std::min(out.size(), start + 200); ++i) {
            auto& m = out[i];
            if (m.removed) {
                m.body.clear();
                m.pinned = false;
                continue;
            }
            visible[m.id] = &m;
            ids.push_back(m.id);
            slots += slots.empty() ? "?" : ",?";
        }
        if (ids.empty()) continue;
        for (const auto& row : db_.query("SELECT message_id,file_name FROM chat_images WHERE message_id IN (" +
                                         slots + ") ORDER BY message_id,position", ids))
            visible.at(row.i64("message_id"))->images.push_back(row.str("file_name"));
    }
    return out;
}

std::vector<ChatMessage> ChatRepository::messages(long long me, long long peer, long long afterId) {
    Params p;
    std::string where = conversation(me, peer, p);
    p.push_back(afterId);
    if (afterId > 0) return select(where + "AND m.id > ? ", p, "ORDER BY m.id ASC LIMIT 2000");
    auto out = select(where + "AND m.id > ? ", p, "ORDER BY m.id DESC LIMIT 200");
    std::reverse(out.begin(), out.end());
    return out;
}

ChatWindow ChatRepository::window(long long me, long long peer, long long before, long long from) {
    Params base;
    const auto where = conversation(me, peer, base);
    ChatWindow result;
    auto& rows = result.messages;
    if (!before && !from) {
        // If a backlog spans multiple pages, start with the first unread message.
        // Otherwise retain the usual recent context.
        auto p = base;
        p.insert(p.end(), {me, me, peer});
        const auto first = db_.scalarInt("SELECT COALESCE(MIN(m.id),0) AS v FROM chat_messages m WHERE " +
            where + "AND m.sender_id <> ? AND m.id > COALESCE((SELECT last_read_id FROM chat_reads "
                    "WHERE user_id = ? AND peer_id = ?),0)", p);
        if (first) {
            p = base;
            p.push_back(first);
            if (db_.queryOne("SELECT m.id FROM chat_messages m WHERE " + where +
                             "AND m.id >= ? ORDER BY m.id LIMIT 1 OFFSET 200", p))
                from = first;
        }
    }
    auto p = base;
    if (from) {
        p.push_back(from);
        rows = select(where + "AND m.id >= ? ", p, "ORDER BY m.id LIMIT 200");
    } else {
        if (before) p.push_back(before);
        rows = select(where + (before ? "AND m.id < ? " : ""), p, "ORDER BY m.id DESC LIMIT 200");
        std::reverse(rows.begin(), rows.end());
    }
    if (!rows.empty()) {
        p = base;
        p.push_back(rows.front().id);
        result.older = !!db_.queryOne("SELECT m.id FROM chat_messages m WHERE " + where + "AND m.id < ? LIMIT 1", p);
        p.back() = rows.back().id;
        result.newer = !!db_.queryOne("SELECT m.id FROM chat_messages m WHERE " + where + "AND m.id > ? LIMIT 1", p);
    }
    return result;
}

std::vector<ChatMessage> ChatRepository::search(long long me, long long peer, const std::string& text) {
    Params p;
    std::string where = conversation(me, peer, p);
    p.push_back("%" + text + "%");
    return select(where + "AND m.is_system = 0 AND m.removed_at IS NULL AND m.body LIKE ? ", p, "ORDER BY m.id DESC LIMIT 50");
}

std::vector<ChatMessage> ChatRepository::pinned(long long me, long long peer) {
    Params p;
    std::string where = conversation(me, peer, p);
    return select(where + "AND m.removed_at IS NULL AND EXISTS (SELECT 1 FROM chat_pins x WHERE x.message_id = m.id) ", p, "ORDER BY m.id DESC LIMIT 100");
}

std::vector<ChatMessage> ChatRepository::withImages(long long me, long long peer) {
    Params p;
    std::string where = conversation(me, peer, p);
    return select(where + "AND m.removed_at IS NULL AND EXISTS (SELECT 1 FROM chat_images i WHERE i.message_id = m.id) ", p, "ORDER BY m.id DESC LIMIT 100");
}

std::optional<ChatMessage> ChatRepository::findById(long long id) {
    auto out = select("m.id = ? ", {id}, "");
    if (out.empty()) return std::nullopt;
    return out.front();
}

void ChatRepository::setPinnedMessage(long long messageId, long long userId, bool pinned, const std::string& now) {
    db_.execute("DELETE FROM chat_pins WHERE message_id = ?", {messageId});
    if (pinned) db_.execute("INSERT INTO chat_pins (message_id, pinned_by, pinned_at) VALUES (?, ?, ?)", {messageId, userId, now});
}

long long ChatRepository::insert(long long sender, long long peer, const std::string& body,
                                 const std::vector<std::string>& images, const std::string& now, bool system,
                                 long long replyTo, bool forwarded) {
    db_.execute("INSERT INTO chat_messages (sender_id, recipient_id, group_id, body, created_at, is_system, reply_to, forwarded) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
                {sender, peer > 0 ? DbValue(peer) : DbValue(), peer < 0 ? DbValue(-peer) : DbValue(), body, now, system ? 1 : 0,
                 replyTo > 0 ? DbValue(replyTo) : DbValue(), forwarded ? 1 : 0});
    long long id = db_.lastInsertId();
    for (size_t i = 0; i < images.size(); ++i)
        db_.execute("INSERT INTO chat_images (message_id, position, file_name) VALUES (?, ?, ?)",
                    {id, static_cast<long long>(i), images[i]});
    return id;
}

void ChatRepository::edit(long long id, const std::string& body, const std::string& now) {
    db_.execute("UPDATE chat_messages SET body = ?, edited_at = ?, edit_count = edit_count + 1 WHERE id = ?", {body, now, id});
}

std::vector<ChatReader> ChatRepository::readers(long long me, long long peer) {
    std::string sql = "SELECT u.id, u.full_name, u.photo, c.last_read_id, c.read_at FROM chat_reads c "
                      "JOIN users u ON u.id = c.user_id ";
    Params p;
    if (peer <= 0) {
        sql += "WHERE c.peer_id = ? AND c.user_id <> ?";
        p = {peer, me};
    } else {
        // in a private chat only the other person's mark matters; they keep it under "my" id
        sql += "WHERE c.peer_id = ? AND c.user_id = ?";
        p = {me, peer};
    }
    std::vector<ChatReader> out;
    for (const auto& r : db_.query(sql, p))
        out.push_back({r.str("full_name"), r.str("read_at"), r.i64("last_read_id"), r.i64("id"), r.str("photo")});
    return out;
}

// A reader who opens the chat again sees the edited text, so their "seen" time moves to now. Without this the
// sender could not tell whether the edit was seen.
void ChatRepository::refreshSeenAfterEdit(long long me, long long peer) {
    std::string from = peer > 0 ? "m.sender_id = ? AND m.recipient_id = ?" : peer < 0 ? "m.group_id = ? AND m.sender_id <> ?" : "m.recipient_id IS NULL AND m.group_id IS NULL AND m.sender_id <> ?";
    Params p = {util::nowTimestamp(), me, peer};
    if (peer > 0) p.insert(p.end(), {peer, me});
    else if (peer < 0) p.insert(p.end(), {-peer, me});
    else p.push_back(me);
    db_.execute("UPDATE chat_reads SET read_at = ? WHERE user_id = ? AND peer_id = ? AND EXISTS (SELECT 1 FROM chat_messages m WHERE " + from +
                    " AND m.id <= chat_reads.last_read_id AND m.edited_at > chat_reads.read_at)",
                p);
}

// read_at is the last time this person opened the conversation, so the other side sees the latest look,
// not only the first one. "<=" lets a repeat visit with no new message move the time.
void ChatRepository::markRead(long long me, long long peer, long long lastId) {
    if (db_.scalarInt("SELECT COUNT(*) AS v FROM chat_reads WHERE user_id = ? AND peer_id = ?", {me, peer}) > 0)
        db_.execute("UPDATE chat_reads SET last_read_id = ?, read_at = ? WHERE user_id = ? AND peer_id = ? AND last_read_id <= ?",
                    {lastId, util::nowTimestamp(), me, peer, lastId});
    else
        db_.execute("INSERT INTO chat_reads (user_id, peer_id, last_read_id, read_at) VALUES (?, ?, ?, ?)",
                    {me, peer, lastId, util::nowTimestamp()});
    refreshSeenAfterEdit(me, peer);
}

long long ChatRepository::unread(long long me, long long peer) {
    long long read = db_.scalarInt(
        "SELECT COALESCE(MAX(last_read_id), 0) AS v FROM chat_reads WHERE user_id = ? AND peer_id = ?", {me, peer});
    Params p;
    std::string where = conversation(me, peer, p);
    p.push_back(me);
    p.push_back(read);
    return db_.scalarInt("SELECT COUNT(*) AS v FROM chat_messages m WHERE " + where + "AND m.sender_id <> ? AND m.id > ?", p);
}

long long ChatRepository::latestId(long long me, long long peer) {
    Params p;
    std::string where = conversation(me, peer, p);
    return db_.scalarInt("SELECT COALESCE(MAX(m.id), 0) AS v FROM chat_messages m WHERE " + where, p);
}

void ChatRepository::fillListState(long long me, ChatPeer& c) {
    Params p;
    std::string where = conversation(me, c.id, p);
    auto last = db_.query("SELECT m.id, m.body, m.created_at, m.removed_at FROM chat_messages m WHERE " + where + "ORDER BY m.id DESC LIMIT 1", p);
    if (!last.empty()) {
        c.lastBody = last.front().str("body");
        c.lastAt = last.front().str("created_at");
        c.lastId = last.front().i64("id");
        if (c.lastBody.empty()) c.lastBody = "Sent a picture";
        if (!last.front().str("removed_at").empty()) c.lastBody = "Message removed";
    }
    c.unread = unread(me, c.id);
    for (const auto& r : db_.query("SELECT pinned, marked_unread FROM chat_prefs WHERE user_id = ? AND peer_id = ?", {me, c.id})) {
        c.pinned = r.i64("pinned") != 0;
        c.markedUnread = r.i64("marked_unread") != 0;
    }
}

void ChatRepository::setPinned(long long me, long long peer, bool pinned) {
    ensurePrefs(db_, me, peer);
    db_.execute("UPDATE chat_prefs SET pinned = ? WHERE user_id = ? AND peer_id = ?", {pinned ? 1 : 0, me, peer});
}

void ChatRepository::setMarkedUnread(long long me, long long peer, bool unread) {
    ensurePrefs(db_, me, peer);
    db_.execute("UPDATE chat_prefs SET marked_unread = ? WHERE user_id = ? AND peer_id = ?", {unread ? 1 : 0, me, peer});
}

std::map<long long, std::string> ChatRepository::nicknames(const std::string& convKey) {
    std::map<long long, std::string> out;
    for (const auto& r : db_.query("SELECT user_id, nickname FROM chat_nicknames WHERE conv_key = ?", {convKey}))
        out[r.i64("user_id")] = r.str("nickname");
    return out;
}

void ChatRepository::setNickname(const std::string& convKey, long long userId, const std::string& nickname) {
    db_.execute("DELETE FROM chat_nicknames WHERE conv_key = ? AND user_id = ?", {convKey, userId});
    if (!nickname.empty())
        db_.execute("INSERT INTO chat_nicknames (conv_key, user_id, nickname) VALUES (?, ?, ?)", {convKey, userId, nickname});
}

std::string ChatRepository::setting(const std::string& key) {
    auto rows = db_.query("SELECT setting_value FROM system_settings WHERE setting_key = ?", {key});
    return rows.empty() ? "" : rows.front().str("setting_value");
}

void ChatRepository::setSetting(const std::string& key, const std::string& value, const std::string& now) {
    if (db_.scalarInt("SELECT COUNT(*) AS v FROM system_settings WHERE setting_key = ?", {key}) > 0)
        db_.execute("UPDATE system_settings SET setting_value = ?, updated_at = ? WHERE setting_key = ?", {value, now, key});
    else
        db_.execute("INSERT INTO system_settings (setting_key, setting_value, updated_at) VALUES (?, ?, ?)", {key, value, now});
}

void ChatRepository::removeForEveryone(long long id, const std::string& now) {
    db_.execute("UPDATE chat_messages SET removed_at = ? WHERE id = ?", {now, id});
    db_.execute("DELETE FROM chat_pins WHERE message_id = ?", {id});
}

void ChatRepository::hide(long long id, long long userId) {
    if (!isHidden(id, userId)) db_.execute("INSERT INTO chat_hidden (message_id, user_id) VALUES (?, ?)", {id, userId});
}

bool ChatRepository::isHidden(long long id, long long userId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM chat_hidden WHERE message_id = ? AND user_id = ?", {id, userId}) > 0;
}
