#include "data/NotificationRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>

#include "data/DatabaseConnection.h"

namespace
{
    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }

    [[noreturn]] void translate(sql::SQLException& error)
    {
        throw DatabaseError(std::string("Notification database error: ") +
                            error.what());
    }
}

NotificationRepository::NotificationRepository(DatabaseConnection& db)
    : m_db(db)
{
}

std::vector<Notification> NotificationRepository::listForUser(int userId,
                                                              int limit)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT notification_id, notification_type, title, message, "
                "COALESCE(entity_type, ''), COALESCE(entity_id, ''), "
                "DATE_FORMAT(created_at, '%Y-%m-%d %H:%i:%s'), "
                "COALESCE(DATE_FORMAT(read_at, '%Y-%m-%d %H:%i:%s'), '') "
                "FROM notifications WHERE user_id = ? "
                "ORDER BY created_at DESC, notification_id DESC LIMIT ?"));
        statement->setInt(1, userId);
        statement->setInt(2, limit);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<Notification> items;
        while (result->next())
        {
            Notification item;
            item.id = result->getInt64(1);
            item.type = str(result->getString(2));
            item.title = str(result->getString(3));
            item.message = str(result->getString(4));
            item.entityType = str(result->getString(5));
            item.entityId = str(result->getString(6));
            item.createdAt = str(result->getString(7));
            item.readAt = str(result->getString(8));
            items.push_back(std::move(item));
        }
        return items;
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

int NotificationRepository::unreadCount(int userId)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT COUNT(*) FROM notifications "
                "WHERE user_id = ? AND read_at IS NULL"));
        statement->setInt(1, userId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        return result->next() ? result->getInt(1) : 0;
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

bool NotificationRepository::markRead(long long notificationId, int userId)
{
    try
    {
        sql::Connection& connection = m_db.get();
        std::unique_ptr<sql::PreparedStatement> update(
            connection.prepareStatement(
                "UPDATE notifications SET read_at = COALESCE(read_at, NOW()) "
                "WHERE notification_id = ? AND user_id = ?"));
        update->setInt64(1, notificationId);
        update->setInt(2, userId);
        update->executeUpdate();

        std::unique_ptr<sql::PreparedStatement> exists(
            connection.prepareStatement(
                "SELECT 1 FROM notifications "
                "WHERE notification_id = ? AND user_id = ?"));
        exists->setInt64(1, notificationId);
        exists->setInt(2, userId);
        std::unique_ptr<sql::ResultSet> result(exists->executeQuery());
        return result->next();
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

int NotificationRepository::markAllRead(int userId)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE notifications SET read_at = NOW() "
                "WHERE user_id = ? AND read_at IS NULL"));
        statement->setInt(1, userId);
        return statement->executeUpdate();
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

void NotificationRepository::notifyUser(
    int userId, const std::string& eventKey, const std::string& type,
    const std::string& title, const std::string& message,
    const std::string& entityType, const std::string& entityId)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "INSERT IGNORE INTO notifications "
                "(user_id, event_key, notification_type, title, message, "
                "entity_type, entity_id) "
                "SELECT user_id, ?, ?, ?, ?, ?, ? FROM users "
                "WHERE user_id = ? AND is_active = 1"));
        statement->setString(1, eventKey);
        statement->setString(2, type);
        statement->setString(3, title);
        statement->setString(4, message);
        if (entityType.empty())
            statement->setNull(5, sql::Types::VARCHAR);
        else
            statement->setString(5, entityType);
        if (entityId.empty())
            statement->setNull(6, sql::Types::VARCHAR);
        else
            statement->setString(6, entityId);
        statement->setInt(7, userId);
        statement->executeUpdate();
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

void NotificationRepository::notifyRole(
    const std::string& role, const std::string& eventKey,
    const std::string& type, const std::string& title,
    const std::string& message, const std::string& entityType,
    const std::string& entityId)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "INSERT IGNORE INTO notifications "
                "(user_id, event_key, notification_type, title, message, "
                "entity_type, entity_id) "
                "SELECT u.user_id, ?, ?, ?, ?, ?, ? "
                "FROM users u JOIN roles r ON r.role_id = u.role_id "
                "WHERE r.role_name = ? AND u.is_active = 1"));
        statement->setString(1, eventKey);
        statement->setString(2, type);
        statement->setString(3, title);
        statement->setString(4, message);
        if (entityType.empty())
            statement->setNull(5, sql::Types::VARCHAR);
        else
            statement->setString(5, entityType);
        if (entityId.empty())
            statement->setNull(6, sql::Types::VARCHAR);
        else
            statement->setString(6, entityId);
        statement->setString(7, role);
        statement->executeUpdate();
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

void NotificationRepository::createDueSoonNotifications()
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "INSERT IGNORE INTO notifications "
                "(user_id, event_key, notification_type, title, message, "
                "entity_type, entity_id) "
                "SELECT a.assigned_to, "
                "CONCAT('assignment_due_soon:', a.assignment_id), "
                "'assignment_due_soon', 'Assignment approaching due date', "
                "CONCAT('Assignment #', a.assignment_id, ' (', "
                "p.product_name, ') is due on ', "
                "DATE_FORMAT(a.due_date, '%Y-%m-%d'), '.'), "
                "'assignment', CAST(a.assignment_id AS CHAR) "
                "FROM record_assignments a "
                "JOIN products p ON p.product_id = a.product_id "
                "JOIN users u ON u.user_id = a.assigned_to AND u.is_active = 1 "
                "WHERE a.assignment_status IN ('PENDING', 'IN_PROGRESS') "
                "AND a.due_date >= CURDATE() "
                "AND a.due_date <= CURDATE() + INTERVAL 2 DAY"));
        statement->executeUpdate();
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}
