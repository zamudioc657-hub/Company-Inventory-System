#pragma once

#include <mutex>
#include <ctime>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "../repositories/UserRepository.h"

// The logged-in user as the rest of the app sees them.
struct AuthUser {
    long long id = 0;
    std::string username, fullName, roleCode, roleName;
    std::string photo;  // shown next to the name in the top bar right after sign-in
    long long roleId = 0;
    std::set<std::string> permissions;

    static bool allowedForRole(const std::string& role, const std::string& code) {
        if (role == "super_admin") return true;
        if (code == "db.manage" || code == "roles.manage") return false;
        if (role == "admin") return true;
        static const std::set<std::string> restricted = {
            "roles.limited", "users.manage", "settings.manage", "users.view",
            "inventory.manage", "categories.manage", "suppliers.manage"};
        return role == "staff" && !restricted.count(code);
    }
    bool can(const std::string& permission) const { return allowedForRole(roleCode, permission) && permissions.count(permission) > 0; }
    bool isSuperAdmin() const { return roleCode == "super_admin"; }
};

class AuthService {
public:
    explicit AuthService(UserRepository& users) : users_(users) {}

    // Throws AppError(401) for a bad login, AppError(429-ish -> 403) when locked.
    // heldLock (if given) is released while the slow password hash runs, so other requests are not blocked
    AuthUser login(const std::string& username, const std::string& password, std::mutex* heldLock = nullptr);

    // Before a delete: throws unless `password` is the signed-in account's password (locks for a minute after 5 mistakes).
    void confirmPassword(long long userId, const std::string& password);

    // For actions staff may not do alone: throws unless these are the credentials of an active admin or super admin.
    // Returns that approver. Wrong passwords lock the username for a minute after 5 mistakes.
    AuthUser approver(const std::string& username, const std::string& password);

    // Used on every request: reloads role and permissions so changes apply immediately.
    std::optional<AuthUser> load(long long userId);

private:
    struct Attempts {
        int failures = 0;
        std::time_t lockedUntil = 0;
    };

    UserRepository& users_;
    std::map<std::string, Attempts> attempts_;
};
