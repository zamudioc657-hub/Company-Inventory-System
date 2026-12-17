#pragma once

#include <optional>
#include <string>

#include "domain/User.h"

class IUserRepository
{
public:
    virtual ~IUserRepository() = default;

    virtual std::optional<UserCredential> findByUsername(
        const std::string& username) = 0;
    virtual void createInitialAdministrator(
        const std::string& username, const std::string& passwordHash,
        const std::string& fullName) = 0;
    virtual void updateProfile(int userId, const std::string& fullName,
                               const std::string& email) = 0;
    virtual void updatePassword(int userId,
                                const std::string& passwordHash) = 0;
};
