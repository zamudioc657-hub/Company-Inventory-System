#pragma once

#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "domain/User.h"

class IUserManagementRepository
{
public:
    virtual ~IUserManagementRepository() = default;

    // All accounts, active and inactive. Never includes password hashes.
    virtual std::vector<UserAccount> listUsers() = 0;
    virtual std::optional<UserAccount> findById(int userId) = 0;
    // Includes inactive accounts: their usernames stay reserved.
    virtual bool usernameExists(const std::string& username) = 0;
    virtual std::vector<std::string> listRoles() = 0;
    virtual std::vector<std::pair<std::string, std::vector<std::string>>>
        listRolePermissions() = 0;
    virtual void setRolePermissions(
        const std::string& role,
        const std::vector<std::string>& permissions) = 0;

    // Creates the account and its role together. Returns the new user id.
    virtual int createUser(const std::string& username,
                           const std::string& passwordHash,
                           const std::string& fullName,
                           const std::string& email,
                           const std::string& role) = 0;
    virtual void updateFullName(int userId, const std::string& fullName) = 0;
    virtual void updateAccountProfile(int userId, const std::string& fullName,
                                      const std::string& email) = 0;
    // These two must refuse to remove the last active Super Admin.
    virtual void deactivateUser(int userId) = 0;
    virtual void activateUser(int userId) = 0;
    virtual void setRole(int userId, const std::string& role) = 0;
};
