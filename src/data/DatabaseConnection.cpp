#include "data/DatabaseConnection.h"

#include <mariadb/conncpp.hpp>

#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    struct Migration
    {
        std::string_view version;
        std::string_view name;
    };

    constexpr std::array<Migration, 21> requiredMigrations{{
        {"001", "initial_scheme"},
        {"002", "category_management"},
        {"003", "authentication"},
        {"004", "roles_permissions"},
        {"005", "audit_logging"},
        {"006", "system_administration_permissions"},
        {"007", "general_system_settings"},
        {"008", "role_permission_alignment"},
        {"009", "super_admin_sitemap"},
        {"010", "staff_assignments"},
        {"011", "audit_change_tracking"},
        {"012", "purchase_orders"},
        {"013", "stock_count_history"},
        {"014", "product_batches"},
        {"015", "notifications"},
        {"016", "ammunition_inventory"},
        {"017", "firearm_registry"},
        {"018", "customer_transactions"},
        {"019", "firearm_issuance_returns"},
        {"020", "firearm_inspection_service_controls"},
        {"021", "ammunition_issuances"},
    }};

    void verifyMigrationState(sql::Connection& connection)
    {
        std::vector<std::pair<std::string, std::string>> applied;
        try
        {
            std::unique_ptr<sql::Statement> statement(
                connection.createStatement());
            std::unique_ptr<sql::ResultSet> results(
                statement->executeQuery(
                    "SELECT version, migration_name "
                    "FROM schema_migrations ORDER BY version"));
            while (results->next())
                applied.emplace_back(results->getString(1),
                                     results->getString(2));
        }
        catch (const sql::SQLException& ex)
        {
            throw DatabaseError(
                std::string("Could not read schema migration tracking. "
                            "Apply migrations 001 through 020 in order, "
                            "starting with 001_initial_scheme.sql. "
                            "Database response: ") +
                ex.what());
        }

        for (const auto& [version, name] : applied)
        {
            bool knownVersion = false;
            for (const Migration& migration : requiredMigrations)
            {
                if (version != migration.version)
                    continue;

                knownVersion = true;
                if (name != migration.name)
                    throw DatabaseError(
                        "Database migration tracking is inconsistent: "
                        "version " + version + " is recorded as '" + name +
                        "', expected '" + std::string(migration.name) + "'.");
                break;
            }
            if (!knownVersion)
                throw DatabaseError(
                    "Database contains unknown migration version " + version +
                    ". Update the application before using this database.");
        }

        std::vector<std::string> missing;
        for (const Migration& migration : requiredMigrations)
        {
            bool found = false;
            for (const auto& [version, name] : applied)
            {
                if (version == migration.version && name == migration.name)
                {
                    found = true;
                    break;
                }
            }
            if (!found)
                missing.emplace_back(std::string(migration.version) + "_" +
                                     std::string(migration.name) + ".sql");
        }

        if (!missing.empty())
        {
            std::string message = "Database schema is outdated. Missing "
                                  "migrations: ";
            for (std::size_t i = 0; i < missing.size(); ++i)
            {
                if (i != 0)
                    message += ", ";
                message += missing[i];
            }
            message += ". Apply the missing migrations in numerical order "
                       "and restart the application.";
            throw DatabaseError(message);
        }
    }

    std::string readEnv(const char* name)
    {
#ifdef _WIN32
        // getenv is flagged as unsafe by MSVC; _dupenv_s is the safe variant.
        char* value = nullptr;
        size_t size = 0;
        if (_dupenv_s(&value, &size, name) != 0 || !value)
            return {};
        std::string result(value);
        std::free(value);
        return result;
#else
        const char* value = std::getenv(name);
        return value ? value : "";
#endif
    }
}

DatabaseConfig DatabaseConfig::fromEnvironment()
{
    DatabaseConfig config;

    if (auto v = readEnv("INVENTORY_DB_HOST"); !v.empty())
        config.host = v;
    if (auto v = readEnv("INVENTORY_DB_NAME"); !v.empty())
        config.database = v;

    if (auto v = readEnv("INVENTORY_DB_PORT"); !v.empty())
    {
        try
        {
            size_t used = 0;
            int port = std::stoi(v, &used);
            if (used != v.size() || port < 1 || port > 65535)
                throw std::out_of_range("port");
            config.port = static_cast<std::uint16_t>(port);
        }
        catch (const std::exception&)
        {
            throw DatabaseError(
                "INVENTORY_DB_PORT must be a number between 1 and 65535.");
        }
    }

    config.user = readEnv("INVENTORY_DB_USER");
    config.password = readEnv("INVENTORY_DB_PASSWORD");

    if (config.user.empty() || config.password.empty())
        throw DatabaseError(
            "Database credentials are not configured. Set the "
            "INVENTORY_DB_USER and INVENTORY_DB_PASSWORD environment "
            "variables.");

    return config;
}

DatabaseConnection::DatabaseConnection(DatabaseConfig config)
    : m_config(std::move(config))
{
}

DatabaseConnection::~DatabaseConnection() = default;
DatabaseConnection::DatabaseConnection(DatabaseConnection&&) noexcept = default;
DatabaseConnection& DatabaseConnection::operator=(DatabaseConnection&&) noexcept = default;

std::string DatabaseConnection::describe() const
{
    return m_config.host + ":" + std::to_string(m_config.port) + "/" +
           m_config.database;
}

bool DatabaseConnection::isConnected() const
{
    if (!m_connection)
        return false;
    try
    {
        return !m_connection->isClosed() && m_connection->isValid();
    }
    catch (const sql::SQLException&)
    {
        return false;
    }
}

void DatabaseConnection::connect()
{
    if (isConnected())
        return;

    m_connection.reset();

    try
    {
        sql::Driver* driver = sql::mariadb::get_driver_instance();

        sql::SQLString url("jdbc:mariadb://" + m_config.host + ":" +
                           std::to_string(m_config.port) + "/" +
                           m_config.database);

        sql::Properties properties({
            {"user", m_config.user},
            {"password", m_config.password},
            {"connectTimeout", "5000"}
        });

        m_connection.reset(driver->connect(url, properties));
    }
    catch (const sql::SQLException& ex)
    {
        // Only the server's message is reported; the credentials are not
        // part of it and are never added here.
        throw DatabaseError("Could not connect to the database at " +
                            describe() + ": " + ex.what());
    }
    catch (const std::exception& ex)
    {
        throw DatabaseError("Could not connect to the database at " +
                            describe() + ": " + ex.what());
    }

    if (!m_connection)
        throw DatabaseError("Could not connect to the database at " +
                            describe() + ".");

    try
    {
        verifyMigrationState(*m_connection);
    }
    catch (...)
    {
        disconnect();
        throw;
    }
}

void DatabaseConnection::ensureConnected()
{
    if (!isConnected())
        connect();
}

void DatabaseConnection::disconnect() noexcept
{
    try
    {
        if (m_connection)
            m_connection->close();
    }
    catch (...)
    {
    }
    m_connection.reset();
}

sql::Connection& DatabaseConnection::get()
{
    ensureConnected();
    return *m_connection;
}
