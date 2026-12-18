#include "ChatService.h"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <set>

#include "../core/Errors.h"
#include "../core/Util.h"
#include "UploadService.h"
#include "Validation.h"

namespace {

const long long kAnyPeer = 2000000000LL;

long long readPeer(const Json& body, const char* key = "with") {
    return validate::whole(body, key, "Conversation", -kAnyPeer, kAnyPeer, false, 0);
}

}  // namespace

void ChatService::checkPeer(const AuthUser& me, long long peer) {
    if (peer == 0) {
        if (!repo_.inEveryone(me.id)) throw forbidden("You are not a member of the group chat.");
        return;
    }
    if (peer < 0) {
        if (!repo_.inGroup(-peer, me.id)) throw notFound("That group chat is not available.");
        return;
    }
    if (peer == me.id) throw badRequest("You cannot chat with yourself.");
    if (!repo_.activeUser(peer)) throw notFound("That user is not available.");
}

std::string ChatService::convKey(long long me, long long peer) {
    if (peer == 0) return "group";
    if (peer < 0) return "g" + std::to_string(-peer);
    return std::to_string(std::min(me, peer)) + "-" + std::to_string(std::max(me, peer));
}

long long ChatService::conversationOf(const AuthUser& me, const ChatMessage& m) {
    if (m.groupId == 0 && m.recipientId > 0) {
        if (m.senderId != me.id && m.recipientId != me.id) throw notFound("Message not found.");
        return m.senderId == me.id ? m.recipientId : m.senderId;
    }
    long long peer = -m.groupId;
    if (peer == 0 ? !repo_.inEveryone(me.id) : !repo_.inGroup(-peer, me.id)) throw notFound("Message not found.");
    return peer;
}

void ChatService::applyNicknames(const AuthUser& me, long long peer, std::vector<ChatMessage>& list) {
    auto names = repo_.nicknames(convKey(me.id, peer));
    for (auto& m : list)
        if (names.count(m.senderId)) m.senderName = names[m.senderId];
}

std::vector<ChatPeer> ChatService::conversations(const AuthUser& me) {
    std::vector<ChatPeer> out;
    if (repo_.inEveryone(me.id)) {
        ChatPeer all;
        std::string name = repo_.setting("chat_group_name");
        all.name = name.empty() ? "Everyone" : name;
        all.role = "All staff and admins";
        all.photo = repo_.setting("chat_group_photo");
        out.push_back(all);
    }
    for (const auto& g : repo_.groupsOf(me.id)) out.push_back(g);
    for (auto c : repo_.users(me.id)) {
        auto names = repo_.nicknames(convKey(me.id, c.id));
        if (names.count(c.id)) {
            c.role = c.name + " - " + c.role;  // keep the real name visible
            c.name = names[c.id];
        }
        out.push_back(c);
    }
    for (auto& c : out) repo_.fillListState(me.id, c);
    std::stable_sort(out.begin(), out.end(), [](const ChatPeer& a, const ChatPeer& b) {
        if (a.pinned != b.pinned) return a.pinned;
        return a.lastId > b.lastId;
    });
    return out;
}

std::vector<ChatMessage> ChatService::read(const AuthUser& me, long long peer, long long afterId) {
    checkPeer(me, peer);
    auto list = repo_.messages(me.id, peer, afterId);
    if (!list.empty()) repo_.markRead(me.id, peer, list.back().id);
    applyNicknames(me, peer, list);
    return list;
}

ChatWindow ChatService::window(const AuthUser& me, long long peer, long long before, long long from) {
    checkPeer(me, peer);
    auto result = repo_.window(me.id, peer, before, from);
    applyNicknames(me, peer, result.messages);
    return result;
}

void ChatService::seen(const AuthUser& me, long long peer, long long id) {
    checkPeer(me, peer);
    auto message = repo_.findById(id);
    if (!message || conversationOf(me, *message) != peer || repo_.isHidden(id, me.id))
        throw notFound("Message not found.");
    repo_.markRead(me.id, peer, id);
    repo_.setMarkedUnread(me.id, peer, false);
}

long long ChatService::send(const AuthUser& me, const Json& body) {
    if (body.at("to").isNull()) throw badRequest("Choose a conversation.");
    long long peer = readPeer(body, "to");
    checkPeer(me, peer);
    const Json& pictures = body.at("images");
    size_t count = pictures.isArray() ? pictures.size() : 0;
    if (count > kMaxImages) throw badRequest("Send up to 3 pictures at a time.");
    std::string text = validate::text(body, "body", "Message", 1000, count == 0);

    // check every picture before saving any, so a bad one does not leave files behind
    std::vector<std::pair<std::string, std::string>> files;  // name, bytes
    for (size_t i = 0; i < count; ++i) {
        std::string bytes = util::base64Decode(pictures.at(i).str());
        if (bytes.size() > 2 * 1024 * 1024) throw badRequest("Each picture must be 2 MB or smaller.");
        std::string ext = uploads::imageExtension(bytes);
        if (ext.empty()) throw badRequest("Only PNG, JPG, GIF or WEBP pictures can be sent.");
        files.emplace_back(util::randomHex(16) + ext, std::move(bytes));
    }
    std::vector<std::string> names;
    if (!files.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(std::filesystem::u8path(config_.resolvePath("data/chat")), ignored);
    }
    for (const auto& file : files) {
        if (!util::writeFile(config_.resolvePath("data/chat/" + file.first), file.second))
            throw AppError(500, "The picture could not be saved.");
        names.push_back(file.first);
    }
    long long replyTo = validate::whole(body, "reply_to", "Reply", 0, kAnyPeer, false, 0);
    if (replyTo > 0 && conversationOf(me, visibleMessage(me, replyTo)) != peer)
        throw badRequest("You can only reply to a message of this conversation.");
    return repo_.insert(me.id, peer, text, names, util::nowTimestamp(), false, replyTo);
}

bool ChatService::canEdit(const AuthUser& me, const ChatMessage& m) const {
    if (m.senderId != me.id || m.system || m.removed || m.body.empty() || m.editCount >= kMaxEdits) return false;
    // timestamps are "YYYY-MM-DD HH:MM:SS", so text comparison is date order
    std::time_t limit = std::time(nullptr) - kEditMinutes * 60;
    char buf[20];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&limit));
    return m.createdAt >= buf;
}

void ChatService::edit(const AuthUser& me, long long id, const Json& body) {
    auto m = repo_.findById(id);
    if (!m || m->senderId != me.id) throw notFound("Message not found.");
    if (!canEdit(me, *m)) throw conflict("This message can no longer be edited.");
    repo_.edit(id, validate::text(body, "body", "Message", 1000), util::nowTimestamp());
}

std::vector<ChatReader> ChatService::readers(const AuthUser& me, long long peer) {
    checkPeer(me, peer);
    auto list = repo_.readers(me.id, peer);
    auto names = repo_.nicknames(convKey(me.id, peer));
    for (auto& r : list)
        if (names.count(r.userId)) r.name = names[r.userId];
    return list;
}

std::string ChatService::imagePath(const AuthUser& me, long long id, long long index) {
    auto m = repo_.findById(id);
    if (!m || repo_.isHidden(id, me.id)) throw notFound("Picture not found.");
    conversationOf(me, *m);
    if (index < 0 || index >= static_cast<long long>(m->images.size())) throw notFound("Picture not found.");
    return config_.resolvePath("data/chat/" + m->images[static_cast<size_t>(index)]);
}

long long ChatService::unread(const AuthUser& me) {
    long long total = 0;
    for (const auto& c : conversations(me)) total += c.unread > 0 ? c.unread : (c.markedUnread ? 1 : 0);
    return total;
}

void ChatService::setState(const AuthUser& me, const Json& body) {
    long long peer = readPeer(body);
    checkPeer(me, peer);
    std::string action = body.at("action").str();
    if (action == "pin" || action == "unpin") {
        repo_.setPinned(me.id, peer, action == "pin");
    } else if (action == "unread") {
        repo_.setMarkedUnread(me.id, peer, true);
    } else if (action == "read") {
        repo_.setMarkedUnread(me.id, peer, false);
        long long last = repo_.latestId(me.id, peer);
        if (last > 0) repo_.markRead(me.id, peer, last);
    } else {
        throw badRequest("Unknown action.");
    }
}

std::vector<ChatMessage> ChatService::search(const AuthUser& me, long long peer, const std::string& textIn) {
    checkPeer(me, peer);
    std::string text = util::trim(textIn);
    if (text.size() < 2 || text.size() > 100) throw badRequest("Type at least 2 characters to search.");
    auto list = repo_.search(me.id, peer, text);
    applyNicknames(me, peer, list);
    return list;
}

std::vector<ChatMessage> ChatService::pinnedMessages(const AuthUser& me, long long peer) {
    checkPeer(me, peer);
    auto list = repo_.pinned(me.id, peer);
    applyNicknames(me, peer, list);
    return list;
}

std::vector<ChatMessage> ChatService::photos(const AuthUser& me, long long peer) {
    checkPeer(me, peer);
    auto list = repo_.withImages(me.id, peer);
    applyNicknames(me, peer, list);
    return list;
}

void ChatService::pinMessage(const AuthUser& me, const Json& body) {
    auto m = repo_.findById(validate::whole(body, "message_id", "Message", 1, kAnyPeer));
    if (!m) throw notFound("Message not found.");
    conversationOf(me, *m);
    if (m->system || m->removed) throw badRequest("This line cannot be pinned.");
    repo_.setPinnedMessage(m->id, me.id, body.at("pinned").boolean(), util::nowTimestamp());
}

std::vector<ChatPeer> ChatService::participants(const AuthUser& me, long long peer) {
    checkPeer(me, peer);
    auto names = repo_.nicknames(convKey(me.id, peer));
    std::vector<long long> ids;
    if (peer > 0) {
        ids = {me.id, peer};
    } else if (peer < 0) {
        ids = repo_.groupMembers(-peer);
    } else {
        ids = {me.id};
        for (const auto& c : repo_.users(me.id))
            if (repo_.inEveryone(c.id)) ids.push_back(c.id);
    }
    std::vector<ChatPeer> out;
    for (long long id : ids) {
        ChatPeer p = profile(id);
        p.role = p.name;
        p.name = names.count(id) ? names[id] : "";
        out.push_back(p);
    }
    return out;
}

void ChatService::setNickname(const AuthUser& me, const Json& body) {
    long long peer = readPeer(body);
    checkPeer(me, peer);
    long long target = validate::whole(body, "user_id", "User", 1, kAnyPeer);
    bool takesPart = target == me.id || (peer > 0 ? target == peer
                                         : peer < 0 ? repo_.inGroup(-peer, target) : repo_.activeUser(target));
    if (!takesPart) throw notFound("That user is not part of this conversation.");

    std::string nickname = validate::text(body, "nickname", "Nickname", 40, false);
    std::string key = convKey(me.id, peer);
    auto current = repo_.nicknames(key);
    if ((current.count(target) ? current[target] : "") == nickname) return;
    repo_.setNickname(key, target, nickname);
    std::string who = profile(target).name;
    repo_.insert(me.id, peer,
                 nickname.empty() ? "removed the nickname of " + who : "set the nickname of " + who + " to \"" + nickname + "\"",
                 {}, util::nowTimestamp(), true);
}

long long ChatService::createGroup(const AuthUser& me, const Json& body) {
    std::string name = validate::text(body, "name", "Group name", 60);
    const Json& list = body.at("members");
    std::set<long long> members;
    for (size_t i = 0; list.isArray() && i < list.size(); ++i) {
        long long id = list.at(i).integer();
        if (id == me.id) continue;
        if (!repo_.activeUser(id)) throw badRequest("One of the chosen people is not available.");
        members.insert(id);
    }
    if (members.empty()) throw badRequest("Choose at least one other person.");

    std::string now = util::nowTimestamp();
    long long groupId = repo_.createGroup(name, me.id, now);
    members.insert(me.id);
    for (long long id : members) repo_.setGroupMember(groupId, id, true);
    repo_.insert(me.id, -groupId, "created the group \"" + name + "\"", {}, now, true);
    return -groupId;
}

void ChatService::updateGroup(const AuthUser& me, const Json& body) {
    long long peer = readPeer(body);
    if (peer > 0) throw badRequest("A private chat has no group settings.");
    checkPeer(me, peer);
    std::string now = util::nowTimestamp();
    if (body.has("name")) {
        std::string name = validate::text(body, "name", "Group name", 60);
        if (peer == 0) repo_.setSetting("chat_group_name", name, now);
        else repo_.setGroupName(-peer, name);
        repo_.insert(me.id, peer, "changed the group name to \"" + name + "\"", {}, now, true);
    }
    if (body.has("photo")) {
        std::string data = body.at("photo").str();
        std::string path = data.empty() ? "" : uploads::saveImage(config_, data);
        if (peer == 0) repo_.setSetting("chat_group_photo", path, now);
        else repo_.setGroupPhoto(-peer, path);
        repo_.insert(me.id, peer, data.empty() ? "removed the group photo" : "changed the group photo", {}, now, true);
    }
}

// Everyone chat: an Admin removes. A group made by a user: its creator or an Admin.
bool ChatService::canRemoveMembers(const AuthUser& me, long long peer) {
    if (peer > 0) return false;
    if (me.can("users.manage")) return true;
    if (peer == 0) return false;
    auto g = repo_.group(-peer);
    return g && g->createdBy == me.id;
}

void ChatService::setMembership(const AuthUser& me, const Json& body) {
    long long peer = readPeer(body);
    if (peer > 0) throw badRequest("A private chat has no members to change.");
    checkPeer(me, peer);
    long long target = validate::whole(body, "user_id", "User", 1, kAnyPeer);
    bool member = body.at("member").boolean();
    if (target == me.id) throw badRequest("You cannot change your own membership.");
    if (!repo_.activeUser(target)) throw notFound("That user is not available.");
    if (!member && !canRemoveMembers(me, peer)) throw forbidden("You cannot remove people from this group.");
    if ((peer == 0 ? repo_.inEveryone(target) : repo_.inGroup(-peer, target)) == member) return;
    if (peer == 0) repo_.setInEveryone(target, member);
    else repo_.setGroupMember(-peer, target, member);
    repo_.insert(me.id, peer, (member ? "added " : "removed ") + profile(target).name, {}, util::nowTimestamp(), true);
}

std::vector<ChatPeer> ChatService::outsideGroup(const AuthUser& me, long long peer) {
    if (peer > 0) throw badRequest("A private chat has no members to change.");
    checkPeer(me, peer);
    std::vector<ChatPeer> out;
    for (const auto& c : repo_.users(me.id))
        if (peer == 0 ? !repo_.inEveryone(c.id) : !repo_.inGroup(-peer, c.id)) out.push_back(c);
    return out;
}

ChatPeer ChatService::profile(long long userId) {
    auto p = repo_.profile(userId);
    if (!p) throw notFound("User not found.");
    return *p;
}

void ChatService::updateOwnProfile(const AuthUser& me, const Json& body) {
    std::string name = validate::text(body, "full_name", "Full name", 100);
    std::string email = validate::text(body, "email", "Email address", 120, false);
    if (!email.empty() && (email.find('@') == std::string::npos || email.find(' ') != std::string::npos))
        throw badRequest("Email address does not look right.");
    repo_.updateProfile(me.id, name, email, validate::phone(body, "phone", "Contact number"), validate::text(body, "description", "Description", 500, false));
}

void ChatService::setOwnPhoto(const AuthUser& me, const Json& body) {
    std::string data = body.at("data").str();
    repo_.setPhoto(me.id, data.empty() ? "" : uploads::saveImage(config_, data));
}

ChatMessage ChatService::visibleMessage(const AuthUser& me, long long id) {
    auto m = repo_.findById(id);
    if (!m || m->system || m->removed || repo_.isHidden(id, me.id)) throw notFound("Message not found.");
    conversationOf(me, *m);
    return *m;
}

void ChatService::removeMessage(const AuthUser& me, const Json& body) {
    long long id = validate::whole(body, "message_id", "Message", 1, kAnyPeer);
    std::string scope = body.at("scope").str();
    if (scope != "everyone" && scope != "me") throw badRequest("Choose remove for everyone or remove for you.");
    auto m = repo_.findById(id);
    if (!m || m->system) throw notFound("Message not found.");
    conversationOf(me, *m);
    if (scope == "me") {
        repo_.hide(id, me.id);
        return;
    }
    if (m->senderId != me.id) throw forbidden("Only the sender can remove a message for everyone.");
    repo_.removeForEveryone(id, util::nowTimestamp());
}

long long ChatService::forward(const AuthUser& me, const Json& body) {
    ChatMessage m = visibleMessage(me, validate::whole(body, "message_id", "Message", 1, kAnyPeer));
    if (body.at("to").isNull()) throw badRequest("Choose where to forward it.");
    long long peer = readPeer(body, "to");
    checkPeer(me, peer);
    return repo_.insert(me.id, peer, m.body, m.images, util::nowTimestamp(), false, 0, true);
}

void ChatService::leave(const AuthUser& me, const Json& body) {
    long long peer = readPeer(body);
    if (peer > 0) throw badRequest("You cannot leave a private chat.");
    checkPeer(me, peer);
    repo_.insert(me.id, peer, "left the group", {}, util::nowTimestamp(), true);
    if (peer == 0) repo_.setInEveryone(me.id, false);
    else repo_.setGroupMember(-peer, me.id, false);
}
