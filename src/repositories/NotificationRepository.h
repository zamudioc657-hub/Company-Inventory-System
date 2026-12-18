#pragma once

#include <string>
#include <vector>

#include "../db/Database.h"
#include "ListPage.h"

struct Notification {
    long long id = 0;
    std::string kind, title, link, createdAt;
    bool read = false;
};

// Stored per user. Who receives one is decided by permission at the moment of the event.
class NotificationRepository {
public:
    explicit NotificationRepository(Database& db) : db_(db) {}

    // refKey (may be empty) prevents telling the same user about the same thing twice
    void add(long long userId, const std::string& kind, const std::string& title, const std::string& link,
             const std::string& refKey = "");
    void addForPermission(const std::string& permission, long long exceptUser, const std::string& kind,
                          const std::string& title, const std::string& link, const std::string& refKey = "");
    // call after stock went down: tells inventory managers when it crosses the minimum or reaches zero
    void stockChanged(long long productId, const std::string& name, long long before, long long after, long long minimum);
    void addOverdueRentals(long long userId);
    // one unread reminder of a kind at a time; a new one is added only after the last was read
    void remind(long long userId, const std::string& kind, const std::string& title, const std::string& link);
    void markKindRead(long long userId, const std::string& kind);

    std::vector<Notification> list(long long userId, bool onlyUnread = false, ListPage* page = nullptr,
                                   bool preview = false);
    long long count(long long userId);
    long long unread(long long userId);
    bool markRead(long long userId, long long id);  // false if it is not this user's
    void markAllRead(long long userId);

private:
    Database& db_;
};
