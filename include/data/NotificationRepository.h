#pragma once

#include "data/INotificationRepository.h"

class DatabaseConnection;

class NotificationRepository : public INotificationRepository
{
public:
    explicit NotificationRepository(DatabaseConnection& db);

    std::vector<Notification> listForUser(int userId, int limit) override;
    int unreadCount(int userId) override;
    bool markRead(long long notificationId, int userId) override;
    int markAllRead(int userId) override;
    void notifyUser(int userId, const std::string& eventKey,
                    const std::string& type, const std::string& title,
                    const std::string& message,
                    const std::string& entityType,
                    const std::string& entityId) override;
    void notifyRole(const std::string& role, const std::string& eventKey,
                    const std::string& type, const std::string& title,
                    const std::string& message,
                    const std::string& entityType,
                    const std::string& entityId) override;
    void createDueSoonNotifications() override;

private:
    DatabaseConnection& m_db;
};
