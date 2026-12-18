#include "NotificationRepository.h"

#include "../core/Util.h"

void NotificationRepository::add(long long userId, const std::string& kind, const std::string& title,
                                 const std::string& link, const std::string& refKey) {
    if (!refKey.empty() &&
        db_.scalarInt("SELECT COUNT(*) AS v FROM notifications WHERE user_id = ? AND ref_key = ?", {userId, refKey}) > 0)
        return;
    db_.execute("INSERT INTO notifications (user_id, kind, title, link, ref_key, created_at) VALUES (?, ?, ?, ?, ?, ?)",
                {userId, kind, title.substr(0, 255), link, refKey.empty() ? DbValue() : DbValue(refKey), util::nowTimestamp()});
}

void NotificationRepository::addForPermission(const std::string& permission, long long exceptUser, const std::string& kind,
                                              const std::string& title, const std::string& link, const std::string& refKey) {
    for (const auto& r : db_.query("SELECT u.id FROM users u JOIN role_permissions rp ON rp.role_id = u.role_id "
                                   "JOIN permissions p ON p.id = rp.permission_id "
                                   "WHERE p.code = ? AND u.status = 'active' AND u.id <> ?",
                                   {permission, exceptUser}))
        add(r.i64("id"), kind, title, link, refKey);
}

void NotificationRepository::stockChanged(long long productId, const std::string& name, long long before,
                                          long long after, long long minimum) {
    std::string title;
    if (after <= 0 && before > 0) title = "Out of stock: " + name;
    else if (after <= minimum && before > minimum) title = "Low stock: " + name + " (" + std::to_string(after) + " left)";
    if (title.empty()) return;
    addForPermission("inventory.manage", 0, "stock", title, "#/inventory?product=" + std::to_string(productId));
}

void NotificationRepository::addOverdueRentals(long long userId) {
    for (const auto& r : db_.query("SELECT r.id, a.name AS asset, m.full_name AS customer FROM rentals r "
                                   "JOIN rental_assets a ON a.id = r.asset_id JOIN members m ON m.id = r.member_id "
                                   "WHERE r.status = 'out' AND r.due_at < ?",
                                   {util::nowTimestamp()}))
        add(userId, "overdue", "Overdue rental: " + r.str("asset") + " - " + r.str("customer"), "#/rentals",
            "overdue:" + std::to_string(r.i64("id")));
}

void NotificationRepository::remind(long long userId, const std::string& kind, const std::string& title,
                                    const std::string& link) {
    if (db_.scalarInt("SELECT COUNT(*) AS v FROM notifications WHERE user_id = ? AND kind = ? AND read_at IS NULL",
                      {userId, kind}) == 0)
        add(userId, kind, title, link);
}

void NotificationRepository::markKindRead(long long userId, const std::string& kind) {
    db_.execute("UPDATE notifications SET read_at = ? WHERE user_id = ? AND kind = ? AND read_at IS NULL",
                {util::nowTimestamp(), userId, kind});
}

long long NotificationRepository::count(long long userId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM notifications WHERE user_id = ?", {userId});
}

std::vector<Notification> NotificationRepository::list(long long userId, bool onlyUnread,
                                                       ListPage* page, bool preview) {
    std::vector<Notification> out;
    std::string sql = "SELECT id, kind, title, link, created_at, read_at FROM notifications WHERE user_id = ?";
    if (onlyUnread) sql += " AND read_at IS NULL";
    sql += " ORDER BY id DESC";
    if (preview) sql += " LIMIT 8";
    else if (page && page->size) sql += page->limit();
    else sql += " LIMIT 200";  // compatibility for existing callers
    for (const auto& r : db_.query(sql, {userId})) {
        Notification n;
        n.id = r.i64("id");
        n.kind = r.str("kind");
        n.title = r.str("title");
        n.link = r.str("link");
        n.createdAt = r.str("created_at");
        n.read = !r.str("read_at").empty();
        out.push_back(n);
    }
    return out;
}

long long NotificationRepository::unread(long long userId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM notifications WHERE user_id = ? AND read_at IS NULL", {userId});
}

bool NotificationRepository::markRead(long long userId, long long id) {
    if (db_.scalarInt("SELECT COUNT(*) AS v FROM notifications WHERE id = ? AND user_id = ?", {id, userId}) == 0) return false;
    db_.execute("UPDATE notifications SET read_at = ? WHERE id = ? AND user_id = ? AND read_at IS NULL", {util::nowTimestamp(), id, userId});
    return true;
}

void NotificationRepository::markAllRead(long long userId) {
    db_.execute("UPDATE notifications SET read_at = ? WHERE user_id = ? AND read_at IS NULL", {util::nowTimestamp(), userId});
}
