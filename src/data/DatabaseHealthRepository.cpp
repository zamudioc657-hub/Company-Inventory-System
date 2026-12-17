#include "data/DatabaseHealthRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>

#include "data/DatabaseConnection.h"

namespace
{
    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }
}

DatabaseHealthRepository::DatabaseHealthRepository(DatabaseConnection& db)
    : m_db(db)
{
}

SystemHealth DatabaseHealthRepository::check()
{
    sql::Connection& connection = m_db.get();
    SystemHealth health;

    std::unique_ptr<sql::Statement> statusStatement(
        connection.createStatement());
    std::unique_ptr<sql::ResultSet> status(
        statusStatement->executeQuery(
            "SELECT DATABASE(), VERSION(), "
            "DATE_FORMAT(CURRENT_TIMESTAMP, '%Y-%m-%d %H:%i:%s')"));
    if (!status->next())
        throw DatabaseError("Database health check returned no status.");

    health.databaseName = str(status->getString(1));
    health.serverVersion = str(status->getString(2));
    health.checkedAt = str(status->getString(3));

    std::unique_ptr<sql::Statement> countStatement(
        connection.createStatement());
    std::unique_ptr<sql::ResultSet> count(
        countStatement->executeQuery(
            "SELECT COUNT(*) FROM information_schema.TABLES "
            "WHERE TABLE_SCHEMA = DATABASE()"));
    if (!count->next())
        throw DatabaseError("Database health check could not count tables.");
    health.tableCount = count->getInt(1);
    return health;
}
