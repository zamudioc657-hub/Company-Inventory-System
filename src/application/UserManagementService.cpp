#include "application/UserManagementService.h"

#include <algorithm>

#include "application/ServiceErrors.h"

namespace
{
    constexpr const char* kBasicRole = "staff";
    const std::vector<std::string>& assignablePermissions()
    {
        static const std::vector<std::string> permissions{
            "dashboard.view", "products.view", "products.create",
            "products.edit", "products.deactivate", "categories.view",
            "categories.create", "categories.edit", "categories.deactivate",
            "suppliers.view", "suppliers.create", "suppliers.edit",
            "suppliers.deactivate", "inventory.view", "inventory.manage",
            "reports.view", "users.manage", "audit.view", "firearms.manage",
            "firearms.clear_service", "customers.manage",
            "system.config.view", "system.config.manage"};
        return permissions;
    }

    constexpr const char* kFixedStaffPermissions[] = {
        "staff.dashboard.view", "staff.assignments.view",
        "staff.assignments.complete", "staff.records.search",
        "staff.reports.view", "system.config.view",
        "account.profile.manage", "account.password.change"};

    std::string trim(const std::string& value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    bool has(const User& user, const char* permission)
    {
        return std::find(user.permissions.begin(), user.permissions.end(),
                         permission) != user.permissions.end();
    }

    void require(const User& actor, const char* permission)
    {
        if (!has(actor, permission))
            throw ValidationError(
                "You are not authorized to perform this action.");
    }

    std::string validFullName(const std::string& raw)
    {
        const std::string fullName = trim(raw);
        if (fullName.empty() || fullName.size() > 150)
            throw ValidationError(
                "Full name is required and must be at most 150 characters.");
        return fullName;
    }
}

UserManagementService::UserManagementService(
    IUserManagementRepository& repository,
    const IPasswordHasher& passwordHasher)
    : m_repository(repository), m_passwordHasher(passwordHasher)
{
}

std::vector<UserAccount> UserManagementService::listUsers(const User& actor)
{
    require(actor, "users.manage");
    return m_repository.listUsers();
}

std::vector<std::string> UserManagementService::assignableRoles(
    const User& actor)
{
    require(actor, "users.manage");
    std::vector<std::string> roles = m_repository.listRoles();
    if (!has(actor, "roles.manage"))
        std::erase_if(roles, [](const std::string& role)
                      { return role != kBasicRole; });
    return roles;
}

std::vector<std::pair<std::string, std::vector<std::string>>>
UserManagementService::rolePermissions(const User& actor)
{
    require(actor, "roles.manage");
    return m_repository.listRolePermissions();
}

void UserManagementService::updateRolePermissions(
    const User& actor, const std::string& role,
    const std::vector<std::string>& permissions)
{
    require(actor, "roles.manage");
    if (role == "super_admin")
        throw ValidationError(
            "Super Admin permissions are fixed to prevent administrator lockout.");
    if (role != "admin" && role != "staff")
        throw ValidationError("That role cannot be edited.");

    std::vector<std::string> normalized;
    for (const std::string& permission : permissions)
    {
        if (std::find(assignablePermissions().begin(),
                      assignablePermissions().end(), permission) ==
            assignablePermissions().end())
            throw ValidationError("Unknown permission.");
        if (role == "admin" &&
            (permission == "roles.manage" ||
             permission == "system.health.view" ||
             permission == "backup.manage" ||
             permission == "backup.restore"))
            throw ValidationError(
                "This permission is reserved for Super Admin.");
        if (role == "staff" &&
            (permission == "users.manage" ||
             permission == "audit.view" ||
             permission == "reports.view" ||
             permission == "system.config.manage" ||
             permission == "categories.create" ||
             permission == "categories.edit" ||
             permission == "categories.deactivate" ||
             permission == "suppliers.create" ||
             permission == "suppliers.edit" ||
             permission == "suppliers.deactivate" ||
             permission == "products.create" ||
             permission == "products.edit" ||
             permission == "products.deactivate" ||
             permission == "inventory.manage" ||
             permission == "firearms.manage" ||
             permission == "firearms.clear_service" ||
             permission == "customers.manage"))
            throw ValidationError(
                "This permission is not available for Staff.");
        if (std::find(normalized.begin(), normalized.end(), permission) ==
            normalized.end())
            normalized.push_back(permission);
    }
    if (role == "staff")
    {
        // Staff work through the assignment workflow. Those grants (and the
        // own-account ones) are fixed: the editable list does not contain
        // them, and replacing the role's grants must not drop them.
        for (const char* fixed : kFixedStaffPermissions)
            if (std::find(normalized.begin(), normalized.end(), fixed) ==
                normalized.end())
                normalized.push_back(fixed);
    }
    else if (std::find(normalized.begin(), normalized.end(),
                       "dashboard.view") == normalized.end())
        throw ValidationError(
            "Dashboard access is required to keep the role usable.");
    if (role == "admin" &&
        std::find(normalized.begin(), normalized.end(), "users.manage") ==
            normalized.end())
        throw ValidationError(
            "Admin must retain user-management access.");

    m_repository.setRolePermissions(role, normalized);
}

bool UserManagementService::canManage(const User& actor,
                                      const UserAccount& target)
{
    return has(actor, "users.manage") &&
           (has(actor, "roles.manage") || target.role == kBasicRole);
}

void UserManagementService::requireExistingRole(const std::string& role)
{
    if (role.empty())
        throw ValidationError("A role is required.");
    const std::vector<std::string> roles = m_repository.listRoles();
    if (std::find(roles.begin(), roles.end(), role) == roles.end())
        throw ValidationError("That role does not exist.");
}

UserAccount UserManagementService::requireManageableUser(const User& actor,
                                                         int userId)
{
    require(actor, "users.manage");
    const auto target = m_repository.findById(userId);
    if (!target)
        throw NotFoundError("User not found.");
    if (!canManage(actor, *target))
        throw ValidationError("You are not authorized to manage this account.");
    return *target;
}

UserAccount UserManagementService::createUser(const User& actor,
                                              const NewUser& request)
{
    require(actor, "users.manage");

    const std::string username = trim(request.username);
    if (username.size() < 3 || username.size() > 100)
        throw ValidationError("Username must be 3 to 100 characters.");
    const std::string fullName = validFullName(request.fullName);
    if (request.email.size() > 254 ||
        (!request.email.empty() &&
         (request.email.find('@') == std::string::npos ||
          request.email.find_first_of("\r\n\t ") != std::string::npos)))
        throw ValidationError("Enter a valid email address.");
    if (request.password.size() < 12 || request.password.size() > 128)
        throw ValidationError("Password must be 12 to 128 characters.");
    requireExistingRole(request.role);
    if (request.role != kBasicRole)
        require(actor, "roles.manage");
    if (m_repository.usernameExists(username))
        throw ValidationError("That username already exists.");

    const int id = m_repository.createUser(
        username, m_passwordHasher.hashPassword(request.password), fullName,
        request.email, request.role);
    return {id, username, fullName, request.role, true, request.email};
}

UserAccount UserManagementService::updateUser(const User& actor, int userId,
                                              const std::string& rawFullName,
                                              const std::string& email)
{
    UserAccount target = requireManageableUser(actor, userId);
    target.fullName = validFullName(rawFullName);
    if (email.size() > 254 ||
        (!email.empty() &&
         (email.find('@') == std::string::npos ||
          email.find_first_of("\r\n\t ") != std::string::npos)))
        throw ValidationError("Enter a valid email address.");
    target.email = email;
    m_repository.updateAccountProfile(userId, target.fullName, target.email);
    return target;
}

void UserManagementService::deactivateUser(const User& actor, int userId)
{
    const UserAccount target = requireManageableUser(actor, userId);
    if (userId == actor.id)
        throw ValidationError("You cannot deactivate your own account.");
    if (!target.active)
        throw ValidationError("That account is already inactive.");
    m_repository.deactivateUser(userId);
}

void UserManagementService::activateUser(const User& actor, int userId)
{
    const UserAccount target = requireManageableUser(actor, userId);
    if (target.active)
        throw ValidationError("That account is already active.");
    m_repository.activateUser(userId);
}

UserAccount UserManagementService::assignRole(const User& actor, int userId,
                                              const std::string& role)
{
    require(actor, "roles.manage");
    UserAccount target = requireManageableUser(actor, userId);
    if (userId == actor.id)
        throw ValidationError("You cannot change your own role.");
    if (!target.active)
        throw ValidationError("Inactive accounts cannot be assigned a role.");
    requireExistingRole(role);
    m_repository.setRole(userId, role);
    target.role = role;
    return target;
}
