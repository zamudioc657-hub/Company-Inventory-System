#include "DatabaseFactory.h"

#include "../core/Util.h"
#include "MySqlDatabase.h"
#include "SqliteDatabase.h"

namespace dbfactory {

bool mysqlSupportCompiledIn() {
#ifdef EPFR_WITH_MYSQL
    return true;
#else
    return false;
#endif
}

std::unique_ptr<Database> open(const DatabaseConfig& cfg, const AppConfig& app) {
    if (cfg.driver == "sqlite") return std::make_unique<SqliteDatabase>(app.resolvePath(cfg.sqlitePath));

    if (cfg.driver == "mysql" || cfg.driver == "mariadb") {
#ifdef EPFR_WITH_MYSQL
        return std::make_unique<MySqlDatabase>(cfg);
#else
        throw DbError(
            "This build does not include the MySQL driver. Rebuild with -DEPFR_WITH_MYSQL=ON "
            "(see README, section 'Connecting to MySQL / MariaDB').");
#endif
    }
    throw DbError("Unknown database driver '" + cfg.driver + "' in config/database.ini");
}

bool schemaPresent(Database& db) {
    try {
        db.query("SELECT 1 AS v FROM users LIMIT 1");
        db.query("SELECT 1 AS v FROM products LIMIT 1");
        db.query("SELECT 1 AS v FROM sales LIMIT 1");
        return true;
    } catch (const DbError&) {
        return false;
    }
}

void installSqliteSchema(Database& db, const AppConfig& app) {
    bool ok = false;
    std::string script = util::readFile(app.resolvePath("database/sqlite/schema.sql"), &ok);
    if (!ok) throw DbError("Could not read database/sqlite/schema.sql");
    runScript(db, script);
}

void runScript(Database& db, const std::string& script) {
    // split on ';' but not inside quoted strings
    std::string stmt;
    bool inQuote = false;
    bool inComment = false;
    // Skip a leading UTF-8 BOM before sending SQL to MariaDB.
    const size_t start = script.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    for (size_t i = start; i < script.size(); ++i) {
        char c = script[i];
        if (inComment) {
            if (c == '\n') inComment = false;
            continue;
        }
        if (!inQuote && c == '-' && i + 1 < script.size() && script[i + 1] == '-') {
            inComment = true;
            continue;
        }
        if (c == '\'') inQuote = !inQuote;
        if (c == ';' && !inQuote) {
            if (!util::trim(stmt).empty()) db.execute(stmt);
            stmt.clear();
            continue;
        }
        stmt += c;
    }
    if (!util::trim(stmt).empty()) db.execute(stmt);
}

}  // namespace dbfactory
