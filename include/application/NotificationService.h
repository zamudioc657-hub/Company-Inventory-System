#pragma once

#include <string>
#include <vector>

#include "data/INotificationRepository.h"
#include "domain/Notification.h"
#include "domain/User.h"

struct NotificationList
{
    std::vector<Notification> items;
    int unreadCount{};
};

class NotificationService
{
public:
    explicit NotificationService(INotificationRepository& repository);

    NotificationList list(const User& user);
    int unreadCount(const User& user);
    bool markRead(const User& user, long long notificationId);
    int markAllRead(const User& user);

    void notifyUser(int userId, const std::string& eventKey,
                    const std::string& type, const std::string& title,
                    const std::string& message,
                    const std::string& entityType,
                    const std::string& entityId);
    void notifyRole(const std::string& role, const std::string& eventKey,
                    const std::string& type, const std::string& title,
                    const std::string& message,
                    const std::string& entityType,
                    const std::string& entityId);
    void createDueSoonNotifications();

private:
    INotificationRepository& m_repository;
};
