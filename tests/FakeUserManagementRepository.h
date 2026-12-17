#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "data/IUserManagementRepository.h"

// Accounts 1 (super_admin), 2 (admin) and 3 (staff).
class FakeUsers : public IUserManagementRepository
{
public:
    std::vector<UserAccount> accounts{
        {1, "root", "Root", "super_admin", true},
        {2, "boss", "Boss", "admin", true},
        {3, "worker", "Worker", "staff", true}};
    std::string storedHash;
    std::string savedRole;
    std::vector<std::string> savedPermissions;

    std::vector<UserAccount> listUsers() override { return accounts; }
    std::optional<UserAccount> findById(int id) override
    {
        for (const auto& account : accounts)
            if (account.id == id)
                return account;
        return std::nullopt;
    }
    bool usernameExists(const std::string& username) override
    {
        return std::any_of(accounts.begin(), accounts.end(),
            [&](const UserAccount& a) { return a.username == username; });
    }
    std::vector<std::string> listRoles() override
    {
        return {"admin", "staff", "super_admin"};
    }
    std::vector<std::pair<std::string, std::vector<std::string>>>
    listRolePermissions() override
    {
        std::vector<std::pair<std::string, std::vector<std::string>>> roles{
            {"admin", {"dashboard.view", "users.manage"}},
            {"staff", {"dashboard.view", "products.view"}},
            {"super_admin", {"dashboard.view", "roles.manage"}}};
        for (auto& [role, permissions] : roles)
            if (role == savedRole)
                permissions = savedPermissions;
        return roles;
    }
    void setRolePermissions(
        const std::string& role,
        const std::vector<std::string>& permissions) override
    {
        savedRole = role;
        savedPermissions = permissions;
    }
    int createUser(const std::string& username, const std::string& hash,
                   const std::string& fullName, const std::string& email,
                   const std::string& role) override
    {
        const int id = static_cast<int>(accounts.size()) + 1;
        accounts.push_back({id, username, fullName, role, true});
        accounts.back().email = email;
        storedHash = hash;
        return id;
    }
    void updateFullName(int id, const std::string& name) override
    {
        accounts.at(id - 1).fullName = name;
    }
    void updateAccountProfile(int id, const std::string& name,
                              const std::string& email) override
    {
        accounts.at(id - 1).fullName = name;
        accounts.at(id - 1).email = email;
    }
    void deactivateUser(int id) override { accounts.at(id - 1).active = false; }
    void activateUser(int id) override { accounts.at(id - 1).active = true; }
    void setRole(int id, const std::string& role) override
    {
        accounts.at(id - 1).role = role;
    }
};
