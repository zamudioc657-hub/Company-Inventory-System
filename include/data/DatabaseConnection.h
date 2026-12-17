#pragma once

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

// Forward declaration so including this header does not pull in the whole
// MariaDB Connector/C++ API. Code that runs queries includes
// <mariadb/conncpp.hpp> itself.
namespace sql { class Connection; }

// Thrown for any database failure. The message never contains the password.
class DatabaseError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// Connection settings. Credentials are never hard-coded: they come from the
// environment (see fromEnvironment()).
struct DatabaseConfig
{
    std::string host = "127.0.0.1";
    std::uint16_t port = 3306;
    std::string database = "inventory_db";
    std::string user;
    std::string password;

    // Reads INVENTORY_DB_HOST, INVENTORY_DB_PORT, INVENTORY_DB_NAME,
    // INVENTORY_DB_USER and INVENTORY_DB_PASSWORD. Host, port and name are
    // optional; user and password are required.
    // Throws DatabaseError if a required variable is missing or the port is
    // invalid.
    static DatabaseConfig fromEnvironment();
};

// Owns a single MariaDB connection. Each new connection verifies that all
// known migrations are recorded. Create one instance for the application and
// share it (by reference) with repositories; do not create a connection per
// query. Not thread-safe: use from one thread, or add external locking.
class DatabaseConnection
{
public:
    explicit DatabaseConnection(DatabaseConfig config);
    ~DatabaseConnection();

    DatabaseConnection(const DatabaseConnection&) = delete;
    DatabaseConnection& operator=(const DatabaseConnection&) = delete;
    DatabaseConnection(DatabaseConnection&&) noexcept;
    DatabaseConnection& operator=(DatabaseConnection&&) noexcept;

    // Opens the connection. No-op if already connected and still valid.
    // Throws DatabaseError with a readable message on failure.
    void connect();

    // Reconnects if the connection was lost; otherwise does nothing.
    void ensureConnected();

    void disconnect() noexcept;

    // True only if a connection exists and the server still answers.
    bool isConnected() const;

    // The live connection. Calls ensureConnected() first, so callers always
    // get a usable connection or a DatabaseError.
    sql::Connection& get();

    // Host/port/database for log messages (never the credentials).
    std::string describe() const;

private:
    DatabaseConfig m_config;
    std::unique_ptr<sql::Connection> m_connection;
};
