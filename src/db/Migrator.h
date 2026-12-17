#pragma once

#include "../config/AppConfig.h"
#include "Database.h"

// Versioned, additive schema changes. Files live in database/migrations/<driver>/NNN_name.sql
// (driver = sqlite or mysql). Each file runs once, in version order, and is recorded in the
// schema_migrations table. Never edit a migration that has been applied; add a new one.
namespace migrator {

// Applies every pending migration and returns how many were applied.
// Throws DbError (naming the failing migration) if one fails.
int migrate(Database& db, const AppConfig& app);

}  // namespace migrator
