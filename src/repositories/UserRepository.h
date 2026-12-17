#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"
#include "../models/Models.h"

struct RoleInfo {
    long long id = 0;
    std::string code, name, description;
    std::vector<std::string> permissions;
};

struct PermissionInfo {
    long long id = 0;
    std::string code, module, description;
};

class UserRepository {
public:
    explicit UserRepository(Database& db) : db_(db) {}

    std::vector<User> list();
    std::optional<User> findById(long long id);
    std::optional<User> findByUsername(const std::string& username);

    long long insert(const User& u, const std::string& createdAt);
    void update(const User& u);
    void setPassword(long long id, const std::string& hash);
    // user_secrets: the sealed password copy and the hashed PIN ("" when there is none)
    std::string sealedPassword(long long id);
    std::string pinHash(long long id);
    void setPinHash(long long id, const std::string& hash);  // "" removes the PIN; both reset the failure count
    int addPinFailure(long long id);                         // returns the new count
    void clearPinFailures(long long id);
    void clearSecrets(long long id);
    void touchLogin(long long id, const std::string& when);
    void remove(long long id, long long actorId = 0);
    bool hasActivity(long long id);
    long long countActiveInRole(long long roleId);

    std::vector<RoleInfo> roles();
    std::optional<RoleInfo> roleById(long long id);
    std::optional<RoleInfo> roleByCode(const std::string& code);
    std::vector<std::string> permissionsForRole(long long roleId);
    std::vector<PermissionInfo> allPermissions();
    void setRolePermissions(long long roleId, const std::vector<std::string>& codes);

private:
    void ensureSecrets(long long id);
    static User fromRow(const Row& r);
    Database& db_;
};
