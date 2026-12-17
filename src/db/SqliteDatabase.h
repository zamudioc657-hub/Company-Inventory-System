#pragma once

#include <string>

#include "Database.h"

struct sqlite3;

// Local demo database. Same SQL as the MySQL driver, stored in a single file.
class SqliteDatabase : public Database {
public:
    explicit SqliteDatabase(const std::string& path);
    ~SqliteDatabase() override;

    std::string driverName() const override { return "sqlite"; }
    std::string description() const override { return "SQLite demo file: " + path_; }

    std::vector<Row> query(const std::string& sql, const Params& params = {}) override;
    long long execute(const std::string& sql, const Params& params = {}) override;
    long long lastInsertId() override;

    void begin() override;
    void commit() override;
    void rollback() override;

private:
    sqlite3* db_ = nullptr;
    std::string path_;
};
