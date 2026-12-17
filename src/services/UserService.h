#pragma once

#include <vector>

#include "../core/Json.h"
#include "../repositories/UserRepository.h"
#include "AuthService.h"

class UserService {
public:
    explicit UserService(UserRepository& users) : users_(users) {}

    std::vector<User> list();
    User create(const AuthUser& actor, const Json& body);
    User update(const AuthUser& actor, long long id, const Json& body);
    void resetPassword(const AuthUser& actor, long long id, const std::string& newPassword);
    void changeOwnPassword(const AuthUser& actor, const std::string& current, const std::string& next);
    // Returns true when the account was deleted, false when it was only disabled
    // because it already has sales or stock history.
    bool remove(const AuthUser& actor, long long id);

    Json rolesAndPermissions();
    // permissions an Admin (roles.limited without roles.manage) may turn on or off, for the Staff role only
    static const std::vector<std::string>& adminCanToggle();
    void setRolePermissions(const AuthUser& actor, long long roleId, const std::vector<std::string>& codes);

private:
    void checkCanManage(const AuthUser& actor, const User& target);
    static void checkPassword(const std::string& pw);

    UserRepository& users_;
};
