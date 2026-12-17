#include "data/AuditRepository.h"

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
        throw DatabaseError(std::string("Audit database error: ") +
                            error.what());
    }
}

AuditRepository::AuditRepository(DatabaseConnection& db) : m_db(db) {}

void AuditRepository::add(const AuditEntry& entry)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "INSERT INTO audit_logs "
                "(actor_user_id, action_name, entity_type, entity_id, "
                "description, previous_value, new_value) "
                "VALUES (?, ?, ?, ?, ?, ?, ?)"));
        if (entry.actorUserId > 0)
            statement->setInt(1, entry.actorUserId);
        else
            statement->setNull(1, sql::Types::INTEGER);
        statement->setString(2, entry.action);
        statement->setString(3, entry.entityType);
        if (entry.entityId.empty())
            statement->setNull(4, sql::Types::VARCHAR);
        else
            statement->setString(4, entry.entityId);
        statement->setString(5, entry.description);
        if (entry.previousValue.empty())
            statement->setNull(6, sql::Types::LONGVARCHAR);
        else
            statement->setString(6, entry.previousValue);
        if (entry.newValue.empty())
            statement->setNull(7, sql::Types::LONGVARCHAR);
        else
            statement->setString(7, entry.newValue);
        statement->executeUpdate();
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}

std::vector<AuditEntry> AuditRepository::listRecent(int limit)
{
    try
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT a.audit_id, COALESCE(a.actor_user_id, 0), "
                "COALESCE(u.username, ''), a.action_name, a.entity_type, "
                "COALESCE(a.entity_id, ''), a.description, "
                "COALESCE(a.previous_value, ''), COALESCE(a.new_value, ''), "
                "DATE_FORMAT(a.created_at, '%Y-%m-%d %H:%i:%s') "
                "FROM audit_logs a "
                "LEFT JOIN users u ON u.user_id = a.actor_user_id "
                "ORDER BY a.created_at DESC, a.audit_id DESC LIMIT ?"));
        statement->setInt(1, limit);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<AuditEntry> entries;
        while (result->next())
        {
            AuditEntry entry;
            entry.id = result->getInt64(1);
            entry.actorUserId = result->getInt(2);
            entry.actorUsername = str(result->getString(3));
            entry.action = str(result->getString(4));
            entry.entityType = str(result->getString(5));
            entry.entityId = str(result->getString(6));
            entry.description = str(result->getString(7));
            entry.previousValue = str(result->getString(8));
            entry.newValue = str(result->getString(9));
            entry.createdAt = str(result->getString(10));
            entries.push_back(std::move(entry));
        }
        return entries;
    }
    catch (sql::SQLException& error)
    {
        translate(error);
    }
}
