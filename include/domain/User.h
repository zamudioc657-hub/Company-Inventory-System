#pragma once

#include <string>
#include <vector>

struct User
{
    int id{};
    std::string username;
    std::string fullName;
    std::string role;
    std::vector<std::string> permissions;
    std::string email;
};

// An account as shown in user management. Deliberately has no password hash.
struct UserAccount
{
    int id{};
    std::string username;
    std::string fullName;
    std::string role;
    bool active = true;
    std::string email;
    std::string createdAt;
};

struct UserCredential
{
    User user;
    std::string passwordHash;
};
