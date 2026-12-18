#include "UserService.h"

#include <algorithm>
#include <set>

#include "../core/Crypto.h"
#include "../core/Errors.h"
#include "../core/Util.h"
#include "Validation.h"

std::vector<User> UserService::list() { return users_.list(); }

void UserService::checkPassword(const std::string& pw) {
    if (pw.size() < 8) throw badRequest("Password must be at least 8 characters long.");
    if (pw.size() > 128) throw badRequest("Password is too long.");
}

// Admins may only look after Staff accounts. Super Admins can manage everyone.
void UserService::checkCanManage(const AuthUser& actor, const User& target) {
    if ((!actor.isSuperAdmin() && actor.roleCode != "admin") || !actor.can("users.manage")) throw forbidden("You do not have permission to manage users.");
    if (!actor.isSuperAdmin() && target.roleCode != "staff")
        throw forbidden("Only a Super Admin can manage Admin and Super Admin accounts.");
}

User UserService::create(const AuthUser& actor, const Json& body) {
    if ((!actor.isSuperAdmin() && actor.roleCode != "admin") || !actor.can("users.manage")) throw forbidden("You do not have permission to manage users.");

    validate::textFields(body, {"username", "full_name", "email", "phone", "status", "password", "role"});
    User u;
    u.username = util::toLower(validate::text(body, "username", "Username", 40));
    if (u.username.size() < 3 || !validate::simpleToken(u.username))
        throw badRequest("Username must be at least 3 characters (letters, numbers, dot, dash, underscore).");
    u.fullName = validate::text(body, "full_name", "Full name", 100);
    u.email = validate::text(body, "email", "Email", 120, false);
    u.phone = validate::phone(body, "phone", "Contact number");
    u.status = body.at("status").str("active");
    if (u.status != "active" && u.status != "disabled") throw badRequest("Invalid status.");
    std::string password = body.at("password").str();
    checkPassword(password);

    auto role = users_.roleByCode(body.at("role").str("staff"));
    if (!role) throw badRequest("Unknown role.");
    if (!actor.isSuperAdmin() && role->code != "staff")
        throw forbidden("Only a Super Admin can create Admin or Super Admin accounts.");
    u.roleId = role->id;

    if (users_.findByUsername(u.username)) throw conflict("That username is already taken.");

    u.passwordHash = crypto::hashPassword(password);
    u.id = users_.insert(u, util::nowTimestamp());
    return *users_.findById(u.id);
}

User UserService::update(const AuthUser& actor, long long id, const Json& body) {
    auto target = users_.findById(id);
    if (!target) throw notFound("User not found.");
    checkCanManage(actor, *target);

    validate::textFields(body, {"username", "full_name", "email", "phone", "status", "role"});
    User u = *target;
    u.fullName = validate::text(body, "full_name", "Full name", 100);
    u.email = validate::text(body, "email", "Email", 120, false);
    u.phone = body.has("phone") ? validate::phone(body, "phone", "Contact number") : target->phone;

    // A username belongs to its owner: only you can change yours, whatever your role.
    if (body.has("username")) {
        std::string name = util::toLower(validate::text(body, "username", "Username", 40));
        if (name != target->username) {
            if (id != actor.id) throw forbidden("A username can only be changed by its owner.");
            if (name.size() < 3 || !validate::simpleToken(name))
                throw badRequest("Username must be at least 3 characters (letters, numbers, dot, dash, underscore).");
            if (users_.findByUsername(name)) throw conflict("That username is already taken.");
            u.username = name;
        }
    }

    std::string roleCode = body.at("role").str(target->roleCode);
    std::string status = body.at("status").str(target->status);
    if (status != "active" && status != "disabled") throw badRequest("Invalid status.");

    auto role = users_.roleByCode(roleCode);
    if (!role) throw badRequest("Unknown role.");
    if (!actor.isSuperAdmin() && role->code != "staff")
        throw forbidden("Only a Super Admin can assign the Admin or Super Admin role.");

    if (id == actor.id && (role->id != target->roleId || status != "active"))
        throw badRequest("You cannot change your own role or disable your own account.");

    // never leave the system without an active Super Admin
    bool wasActiveSuper = target->roleCode == "super_admin" && target->status == "active";
    bool stillActiveSuper = role->code == "super_admin" && status == "active";
    if (wasActiveSuper && !stillActiveSuper && users_.countActiveInRole(target->roleId) <= 1)
        throw badRequest("There must be at least one active Super Admin.");

    u.roleId = role->id;
    u.status = status;
    users_.update(u);
    return *users_.findById(id);
}

void UserService::resetPassword(const AuthUser& actor, long long id, const std::string& newPassword) {
    auto target = users_.findById(id);
    if (!target) throw notFound("User not found.");
    checkCanManage(actor, *target);
    checkPassword(newPassword);
    users_.setPassword(id, crypto::hashPassword(newPassword));
}

void UserService::changeOwnPassword(const AuthUser& actor, const std::string& current, const std::string& next) {
    auto me = users_.findById(actor.id);
    if (!me) throw notFound("User not found.");
    if (!crypto::verifyPassword(current, me->passwordHash)) throw badRequest("Your current password is incorrect.");
    checkPassword(next);
    users_.setPassword(actor.id, crypto::hashPassword(next));
}

bool UserService::remove(const AuthUser& actor, long long id) {
    auto target = users_.findById(id);
    if (!target) throw notFound("User not found.");
    checkCanManage(actor, *target);
    if (id == actor.id) throw badRequest("You cannot delete your own account.");
    if (target->roleCode == "super_admin" && target->status == "active" && users_.countActiveInRole(target->roleId) <= 1)
        throw badRequest("There must be at least one active Super Admin.");

    if (users_.hasActivity(id)) {
        User u = *target;
        u.status = "disabled";
        users_.update(u);
        return false;
    }
    users_.remove(id, actor.id);
    return true;
}

Json UserService::rolesAndPermissions() {
    Json out = Json::object();
    Json roles = Json::array();
    for (const auto& r : users_.roles()) {
        Json j = Json::object();
        j["id"] = r.id;
        j["code"] = r.code;
        j["name"] = r.name;
        j["description"] = r.description;
        Json perms = Json::array();
        for (const auto& p : r.permissions) perms.push(p);
        j["permissions"] = perms;
        j["locked"] = r.code == "super_admin";
        roles.push(j);
    }
    out["roles"] = roles;

    Json perms = Json::array();
    for (const auto& p : users_.allPermissions()) {
        Json j = Json::object();
        j["code"] = p.code;
        j["module"] = p.module;
        j["description"] = p.description;
        perms.push(j);
    }
    out["permissions"] = perms;
    return out;
}

// The only permissions an Admin may turn on or off, and only for the Staff role. Everything that manages
// money, accounts, roles, settings or the database stays out of this list.
const std::vector<std::string>& UserService::adminCanToggle() {
    static const std::vector<std::string> codes = {
        "dashboard.view", "inventory.view", "stock.adjust", "categories.view", "suppliers.view", "sales.create",
        "sales.view_own", "sales.view_all", "receipts.print", "members.view", "reports.daily", "reports.submit", "chat.use"};
    return codes;
}

void UserService::setRolePermissions(const AuthUser& actor, long long roleId, const std::vector<std::string>& codes) {
    const bool full = actor.isSuperAdmin() && actor.can("roles.manage");
    if (!full && (actor.roleCode != "admin" || !actor.can("roles.limited"))) throw forbidden("You do not have permission to change role permissions.");
    auto role = users_.roleById(roleId);
    if (!role) throw notFound("Role not found.");
    if (role->code == "super_admin") throw badRequest("The Super Admin role always has every permission.");
    if (!full && role->code != "staff") throw forbidden("You can only change the Staff role.");

    std::set<std::string> valid;
    for (const auto& p : users_.allPermissions()) valid.insert(p.code);
    std::set<std::string> wanted;
    for (const auto& c : codes) {
        if (!valid.count(c)) throw badRequest("Unknown permission code.");
        // this one stays with the Super Admin so nobody else can hand out role editing
        if (c == "roles.manage") throw badRequest("Only Super Admin can manage all roles.");
        if (!AuthUser::allowedForRole(role->code, c)) throw forbidden("Reserved administrative permission.");
        if (!wanted.insert(c).second) throw badRequest("Duplicate permission code.");
    }

    if (!full) {
        // an Admin may change only the listed permissions: any other difference from today's set is refused, not ignored
        const auto& allowed = adminCanToggle();
        auto isAllowed = [&](const std::string& c) { return std::find(allowed.begin(), allowed.end(), c) != allowed.end(); };
        std::set<std::string> current;
        for (const auto& c : users_.permissionsForRole(roleId)) current.insert(c);
        for (const auto& c : wanted)
            if (!current.count(c) && !isAllowed(c)) throw forbidden("You cannot turn on '" + c + "'. Ask the Super Admin.");
        for (const auto& c : current)
            if (!wanted.count(c) && !isAllowed(c)) throw forbidden("You cannot turn off '" + c + "'. Ask the Super Admin.");
    }
    users_.setRolePermissions(roleId, std::vector<std::string>(wanted.begin(), wanted.end()));
}
