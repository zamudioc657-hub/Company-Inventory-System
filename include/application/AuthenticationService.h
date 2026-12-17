#pragma once

#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "application/PasswordHasher.h"
#include "data/IUserRepository.h"

struct LoginResult
{
    std::string sessionToken;
    User user;
};

class AuthenticationService
{
public:
    AuthenticationService(IUserRepository& repository,
                          const IPasswordHasher& passwordHasher);

    LoginResult login(const std::string& username,
                      const std::string& password);
    std::optional<User> currentSession(const std::string& sessionToken);
    // The session's user with role and permissions re-read from the database.
    // Throws if the session is invalid or the account is no longer active.
    User requireCurrentUser(const std::string& sessionToken);
    void logout(const std::string& sessionToken);
    User updateMyProfile(const std::string& sessionToken,
                         const std::string& fullName,
                         const std::string& email);
    void changePassword(const std::string& sessionToken,
                        const std::string& currentPassword,
                        const std::string& newPassword);
    void authorize(const std::string& sessionToken,
                   const std::string& action);
    void createInitialAdministrator(const std::string& username,
                                    const std::string& password,
                                    const std::string& fullName);
    // The permission an action needs: empty for "any signed-in user",
    // "unmapped.action" (never granted) for names without a rule.
    static std::string requiredPermission(const std::string& action);

private:
    struct Session
    {
        User user;
        std::chrono::steady_clock::time_point createdAt;
        std::chrono::steady_clock::time_point lastActivity;
    };

    struct LoginFailures
    {
        int attempts{};
        std::chrono::steady_clock::time_point lockedUntil{};
        std::chrono::steady_clock::time_point lastAttempt{};
    };

    std::optional<User> getSessionLocked(const std::string& token,
                                         bool touch);

    IUserRepository& m_repository;
    const IPasswordHasher& m_passwordHasher;
    std::string m_dummyHash;
    std::map<std::string, Session> m_sessions;
    std::map<std::string, LoginFailures> m_loginFailures;
    std::mutex m_mutex;
};
