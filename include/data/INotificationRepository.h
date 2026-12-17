#pragma once

#include <string>
#include <vector>

#include "domain/Notification.h"

class INotificationRepository
{
public:
    virtual ~INotificationRepository() = default;

    virtual std::vector<Notification> listForUser(int userId, int limit) = 0;
    virtual int unreadCount(int userId) = 0;
    virtual bool markRead(long long notificationId, int userId) = 0;
    virtual int markAllRead(int userId) = 0;
    virtual void notifyUser(int userId, const std::string& eventKey,
                            const std::string& type, const std::string& title,
                            const std::string& message,
                            const std::string& entityType,
                            const std::string& entityId) = 0;
    virtual void notifyRole(const std::string& role,
                            const std::string& eventKey,
                            const std::string& type,
                            const std::string& title,
                            const std::string& message,
                            const std::string& entityType,
                            const std::string& entityId) = 0;
    virtual void createDueSoonNotifications() = 0;
};
