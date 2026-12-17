#include "UserRepository.h"

#include "RecycleBin.h"

namespace {

const char* kUserSelect =
    "SELECT u.id, u.username, u.full_name, u.email, u.phone, u.photo, u.password_hash, u.role_id, r.code AS role_code, "
    "r.name AS role_name, u.status, u.created_at, u.last_login "
    "FROM users u JOIN roles r ON r.id = u.role_id ";

}  // namespace

User UserRepository::fromRow(const Row& r) {
    User u;
    u.id = r.i64("id");
    u.username = r.str("username");
    u.fullName = r.str("full_name");
    u.email = r.str("email");
    u.phone = r.str("phone");
    u.photo = r.str("photo");
    u.passwordHash = r.str("password_hash");
    u.roleId = r.i64("role_id");
    u.roleCode = r.str("role_code");
    u.roleName = r.str("role_name");
    u.status = r.str("status");
    u.createdAt = r.str("created_at");
    u.lastLogin = r.str("last_login");
    return u;
}

std::vector<User> UserRepository::list() {
    std::vector<User> out;
    for (const auto& r : db_.query(std::string(kUserSelect) + "ORDER BY r.id DESC, u.full_name")) out.push_back(fromRow(r));
    return out;
}

std::optional<User> UserRepository::findById(long long id) {
    auto rows = db_.query(std::string(kUserSelect) + "WHERE u.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return fromRow(rows.front());
}

std::optional<User> UserRepository::findByUsername(const std::string& username) {
    auto rows = db_.query(std::string(kUserSelect) + "WHERE LOWER(u.username) = LOWER(?)", {username});
    if (rows.empty()) return std::nullopt;
    return fromRow(rows.front());
}

long long UserRepository::insert(const User& u, const std::string& createdAt) {
    db_.execute(
        "INSERT INTO users (username, full_name, email, phone, password_hash, role_id, status, created_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
        {u.username, u.fullName, u.email, u.phone, u.passwordHash, u.roleId, u.status, createdAt});
    return db_.lastInsertId();
}

void UserRepository::update(const User& u) {
    db_.execute("UPDATE users SET username = ?, full_name = ?, email = ?, phone = ?, role_id = ?, status = ? WHERE id = ?",
                {u.username, u.fullName, u.email, u.phone, u.roleId, u.status, u.id});
}

void UserRepository::setPassword(long long id, const std::string& hash) {
    db_.execute("UPDATE users SET password_hash = ? WHERE id = ?", {hash, id});
}

void UserRepository::ensureSecrets(long long id) {
    if (db_.scalarInt("SELECT COUNT(*) AS v FROM user_secrets WHERE user_id = ?", {id}) == 0)
        db_.execute("INSERT INTO user_secrets (user_id) VALUES (?)", {id});
}

std::string UserRepository::sealedPassword(long long id) {
    auto rows = db_.query("SELECT password_enc FROM user_secrets WHERE user_id = ?", {id});
    return rows.empty() ? "" : rows[0].str("password_enc");
}

std::string UserRepository::pinHash(long long id) {
    auto rows = db_.query("SELECT pin_hash FROM user_secrets WHERE user_id = ?", {id});
    return rows.empty() ? "" : rows[0].str("pin_hash");
}


void UserRepository::setPinHash(long long id, const std::string& hash) {
    ensureSecrets(id);
    db_.execute("UPDATE user_secrets SET pin_hash = ?, pin_failures = 0 WHERE user_id = ?",
                {hash.empty() ? DbValue() : DbValue(hash), id});
}

int UserRepository::addPinFailure(long long id) {
    db_.execute("UPDATE user_secrets SET pin_failures = pin_failures + 1 WHERE user_id = ?", {id});
    return static_cast<int>(db_.scalarInt("SELECT pin_failures AS v FROM user_secrets WHERE user_id = ?", {id}));
}

void UserRepository::clearPinFailures(long long id) {
    db_.execute("UPDATE user_secrets SET pin_failures = 0 WHERE user_id = ?", {id});
}

void UserRepository::clearSecrets(long long id) { db_.execute("DELETE FROM user_secrets WHERE user_id = ?", {id}); }

void UserRepository::touchLogin(long long id, const std::string& when) {
    db_.execute("UPDATE users SET last_login = ? WHERE id = ?", {when, id});
}

void UserRepository::remove(long long id, long long actorId) {
    DbTransaction tx(db_);
    RecycleBin(db_).keep("user", id, actorId);
    db_.execute("DELETE FROM users WHERE id = ?", {id});
    tx.commit();
}

bool UserRepository::hasActivity(long long id) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM sales WHERE user_id = ? OR voided_by = ?", {id, id}) > 0 ||
           db_.scalarInt("SELECT COUNT(*) AS v FROM inventory_movements WHERE user_id = ?", {id}) > 0;
}

long long UserRepository::countActiveInRole(long long roleId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM users WHERE role_id = ? AND status = 'active'", {roleId});
}

std::vector<std::string> UserRepository::permissionsForRole(long long roleId) {
    std::vector<std::string> out;
    for (const auto& r : db_.query("SELECT p.code FROM role_permissions rp JOIN permissions p ON p.id = rp.permission_id "
                                   "WHERE rp.role_id = ? ORDER BY p.id",
                                   {roleId}))
        out.push_back(r.str("code"));
    return out;
}

std::vector<RoleInfo> UserRepository::roles() {
    std::vector<RoleInfo> out;
    for (const auto& r : db_.query("SELECT id, code, name, description FROM roles ORDER BY id")) {
        RoleInfo ri;
        ri.id = r.i64("id");
        ri.code = r.str("code");
        ri.name = r.str("name");
        ri.description = r.str("description");
        ri.permissions = permissionsForRole(ri.id);
        out.push_back(std::move(ri));
    }
    return out;
}

std::optional<RoleInfo> UserRepository::roleById(long long id) {
    for (auto& r : roles())
        if (r.id == id) return r;
    return std::nullopt;
}

std::optional<RoleInfo> UserRepository::roleByCode(const std::string& code) {
    for (auto& r : roles())
        if (r.code == code) return r;
    return std::nullopt;
}

std::vector<PermissionInfo> UserRepository::allPermissions() {
    std::vector<PermissionInfo> out;
    for (const auto& r : db_.query("SELECT id, code, module, description FROM permissions ORDER BY id")) {
        PermissionInfo p;
        p.id = r.i64("id");
        p.code = r.str("code");
        p.module = r.str("module");
        p.description = r.str("description");
        out.push_back(std::move(p));
    }
    return out;
}

void UserRepository::setRolePermissions(long long roleId, const std::vector<std::string>& codes) {
    DbTransaction tx(db_);
    db_.execute("DELETE FROM role_permissions WHERE role_id = ?", {roleId});
    for (const auto& code : codes)
        db_.execute("INSERT INTO role_permissions (role_id, permission_id) SELECT ?, id FROM permissions WHERE code = ?",
                    {roleId, code});
    tx.commit();
}
