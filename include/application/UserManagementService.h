#pragma once

#include <string>
#include <utility>
#include <vector>

#include "application/PasswordHasher.h"
#include "data/IUserManagementRepository.h"

struct NewUser
{
    std::string username;
    std::string fullName;
    std::string password;
    std::string role;
    std::string email;
};

// Business rules for managing accounts. `actor` is the signed-in user with
// role and permissions freshly read from the database.
//
// users.manage: view accounts, and create, edit and deactivate Staff accounts.
// roles.manage (additionally): manage any account and assign any role.
class UserManagementService
{
public:
    UserManagementService(IUserManagementRepository& repository,
                          const IPasswordHasher& passwordHasher);

    std::vector<UserAccount> listUsers(const User& actor);
    // Roles the actor may give to a new account.
    std::vector<std::string> assignableRoles(const User& actor);
    std::vector<std::pair<std::string, std::vector<std::string>>>
        rolePermissions(const User& actor);
    void updateRolePermissions(const User& actor, const std::string& role,
                               const std::vector<std::string>& permissions);
    static bool canManage(const User& actor, const UserAccount& target);

    UserAccount createUser(const User& actor, const NewUser& request);
    UserAccount updateUser(const User& actor, int userId,
                           const std::string& fullName,
                           const std::string& email = "");
    void deactivateUser(const User& actor, int userId);
    void activateUser(const User& actor, int userId);
    UserAccount assignRole(const User& actor, int userId,
                           const std::string& role);

private:
    UserAccount requireManageableUser(const User& actor, int userId);
    void requireExistingRole(const std::string& role);

    IUserManagementRepository& m_repository;
    const IPasswordHasher& m_passwordHasher;
};
