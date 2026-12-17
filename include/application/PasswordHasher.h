#pragma once

#include <string>

class IPasswordHasher
{
public:
    virtual ~IPasswordHasher() = default;
    virtual std::string hashPassword(const std::string& password) const = 0;
    virtual bool verifyPassword(const std::string& password,
                                const std::string& encodedHash) const = 0;
    virtual std::string generateToken() const = 0;
};

class PasswordHasher final : public IPasswordHasher
{
public:
    std::string hashPassword(const std::string& password) const override;
    bool verifyPassword(const std::string& password,
                        const std::string& encodedHash) const override;
    std::string generateToken() const override;
};
