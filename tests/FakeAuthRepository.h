#pragma once

#include <map>
#include <optional>
#include <stdexcept>
#include <string>

#include "application/PasswordHasher.h"
#include "data/IUserRepository.h"

class FakeAuthRepository : public IUserRepository
{
public:
    std::map<std::string, UserCredential> users;
    bool administratorCreated = false;
    std::string createdUsername;
    std::string createdHash;
    std::string createdFullName;

    std::optional<UserCredential> findByUsername(
        const std::string& username) override
    {
        const auto found = users.find(username);
        if (found == users.end())
            return std::nullopt;
        return found->second;
    }

    void createInitialAdministrator(
        const std::string& username, const std::string& passwordHash,
        const std::string& fullName) override
    {
        if (administratorCreated)
            throw std::runtime_error(
                "An administrator has already been provisioned.");
        administratorCreated = true;
        createdUsername = username;
        createdHash = passwordHash;
        createdFullName = fullName;
    }

    void updateProfile(int userId, const std::string& fullName,
                       const std::string& email) override
    {
        for (auto& [username, credential] : users)
        {
            if (credential.user.id == userId)
            {
                credential.user.fullName = fullName;
                credential.user.email = email;
                return;
            }
        }
        throw std::runtime_error("User not found.");
    }

    void updatePassword(int userId,
                        const std::string& passwordHash) override
    {
        for (auto& [username, credential] : users)
        {
            if (credential.user.id == userId)
            {
                credential.passwordHash = passwordHash;
                return;
            }
        }
        throw std::runtime_error("User not found.");
    }
};

class FakePasswordHasher : public IPasswordHasher
{
public:
    mutable int verifies = 0;
    mutable int nextToken = 1;

    std::string hashPassword(const std::string& password) const override
    {
        return "fake-hash:" + password;
    }

    bool verifyPassword(const std::string& password,
                        const std::string& encodedHash) const override
    {
        ++verifies;
        return encodedHash == "fake-hash:" + password;
    }

    std::string generateToken() const override
    {
        return "session-" + std::to_string(nextToken++);
    }
};
