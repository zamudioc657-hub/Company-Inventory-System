#pragma once

#include <memory>
#include <string>

#include "../config/AppConfig.h"
#include "Database.h"

namespace dbfactory {

// Opens a connection for the configured driver. Throws DbError with a readable
// message when the driver is unavailable or the server cannot be reached.
std::unique_ptr<Database> open(const DatabaseConfig& cfg, const AppConfig& app);

bool mysqlSupportCompiledIn();

// Checks that the expected tables exist.
bool schemaPresent(Database& db);

// Runs database/sqlite/schema.sql on an empty SQLite file. MySQL databases are
// created by importing database/mysql/*.sql with HeidiSQL instead.
void installSqliteSchema(Database& db, const AppConfig& app);

// Runs every statement of a plain SQL script (';' separated, '--' comments allowed).
void runScript(Database& db, const std::string& script);

}  // namespace dbfactory
