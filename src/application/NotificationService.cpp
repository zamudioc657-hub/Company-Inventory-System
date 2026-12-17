#include "application/NotificationService.h"

#include "application/ServiceErrors.h"

namespace
{
    void requireUser(const User& user)
    {
        if (user.id <= 0)
            throw ValidationError("Authentication required.");
    }

    void validateId(long long id)
    {
        if (id <= 0)
            throw ValidationError("A valid notification id is required.");
    }
}

NotificationService::NotificationService(INotificationRepository& repository)
    : m_repository(repository)
{
}

NotificationList NotificationService::list(const User& user)
{
    requireUser(user);
    m_repository.createDueSoonNotifications();
    return {m_repository.listForUser(user.id, 100),
            m_repository.unreadCount(user.id)};
}

int NotificationService::unreadCount(const User& user)
{
    requireUser(user);
    m_repository.createDueSoonNotifications();
    return m_repository.unreadCount(user.id);
}

bool NotificationService::markRead(const User& user,
                                   long long notificationId)
{
    requireUser(user);
    validateId(notificationId);
    return m_repository.markRead(notificationId, user.id);
}

int NotificationService::markAllRead(const User& user)
{
    requireUser(user);
    return m_repository.markAllRead(user.id);
}

void NotificationService::notifyUser(
    int userId, const std::string& eventKey, const std::string& type,
    const std::string& title, const std::string& message,
    const std::string& entityType, const std::string& entityId)
{
    m_repository.notifyUser(userId, eventKey, type, title, message,
                            entityType, entityId);
}

void NotificationService::notifyRole(
    const std::string& role, const std::string& eventKey,
    const std::string& type, const std::string& title,
    const std::string& message, const std::string& entityType,
    const std::string& entityId)
{
    m_repository.notifyRole(role, eventKey, type, title, message,
                            entityType, entityId);
}

void NotificationService::createDueSoonNotifications()
{
    m_repository.createDueSoonNotifications();
}
