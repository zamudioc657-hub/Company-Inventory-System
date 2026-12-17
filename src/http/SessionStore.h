#pragma once

#include <ctime>
#include <map>
#include <mutex>
#include <optional>
#include <string>

class SessionStore {
public:
    explicit SessionStore(int idleSeconds = 30 * 60, int maxSeconds = 8 * 3600)
        : idleSeconds_(idleSeconds), maxSeconds_(maxSeconds) {}

    std::string create(long long userId);
    // touch = false for background polling, which must not keep an unattended session alive
    std::optional<long long> lookup(const std::string& token, bool touch = true);
    void revoke(long long userId, const std::string& keep = {});
    void destroy(const std::string& token);

private:
    struct Session {
        long long userId = 0;
        std::time_t created = 0;
        std::time_t lastSeen = 0;
    };

    bool expired(const Session& session, std::time_t now) const {
        return now < session.lastSeen || now - session.lastSeen >= idleSeconds_ ||
               now - session.created >= maxSeconds_;
    }

    int idleSeconds_, maxSeconds_;
    std::mutex mutex_;
    std::map<std::string, Session> sessions_;
};
