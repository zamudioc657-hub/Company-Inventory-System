#include "Migrator.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>
#include <vector>

#include "../core/Util.h"
#include "DatabaseFactory.h"

namespace fs = std::filesystem;

namespace migrator {

namespace {

struct Migration {
    std::string version, name, path;
};

bool allDigits(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s)
        if (!std::isdigit(c)) return false;
    return true;
}

// Files are named NNN_description.sql with a three-digit version so a plain string sort is the right order.
std::vector<Migration> findMigrations(const std::string& dir) {
    std::vector<Migration> out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".sql") continue;
        std::string stem = entry.path().stem().u8string();
        size_t us = stem.find('_');
        if (us != 3 || !allDigits(stem.substr(0, 3))) continue;
        out.push_back({stem.substr(0, 3), stem, entry.path().u8string()});
    }
    std::sort(out.begin(), out.end(), [](const Migration& a, const Migration& b) { return a.version < b.version; });
    return out;
}

}  // namespace

int migrate(Database& db, const AppConfig& app) {
    const bool sqlite = db.driverName() == "sqlite";
    const std::string dir = app.resolvePath(std::string("database/migrations/") + (sqlite ? "sqlite" : "mysql"));
    if (!fs::is_directory(fs::u8path(dir)))
        throw DbError("Cannot find the migrations folder: " + dir);

    if (sqlite || db.query("SELECT 1 AS present FROM information_schema.tables "
                           "WHERE table_schema=DATABASE() AND table_name='schema_migrations'").empty())
        db.execute(
        "CREATE TABLE IF NOT EXISTS schema_migrations ("
        "version VARCHAR(10) NOT NULL PRIMARY KEY, name VARCHAR(120) NOT NULL, applied_at VARCHAR(19) NOT NULL)");

    std::set<std::string> done;
    for (const auto& r : db.query("SELECT version FROM schema_migrations")) done.insert(r.str("version"));

    int applied = 0;
    for (const auto& m : findMigrations(dir)) {
        if (done.count(m.version)) continue;

        bool ok = false;
        std::string script = util::readFile(m.path, &ok);
        if (!ok) throw DbError("Could not read migration " + m.name);

        try {
            // SQLite can roll back schema changes. MySQL/MariaDB commits each DDL statement by itself,
            // so there a failed migration may stay half-applied; keep migrations small.
            if (sqlite) {
                DbTransaction tx(db);
                dbfactory::runScript(db, script);
                db.execute("INSERT INTO schema_migrations (version, name, applied_at) VALUES (?, ?, ?)",
                           {m.version, m.name, util::nowTimestamp()});
                tx.commit();
            } else {
                dbfactory::runScript(db, script);
                db.execute("INSERT INTO schema_migrations (version, name, applied_at) VALUES (?, ?, ?)",
                           {m.version, m.name, util::nowTimestamp()});
            }
        } catch (const DbError& e) {
            throw DbError("Migration " + m.name + " failed: " + e.what());
        }
        ++applied;
    }
    return applied;
}

}  // namespace migrator
