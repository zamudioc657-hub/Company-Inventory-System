#pragma once

#include <memory>
#include <string>

#include "../config/AppConfig.h"
#include "Database.h"

#ifdef EPFR_WITH_MYSQL

struct st_mysql;

class MySqlDatabase : public Database {
public:
    explicit MySqlDatabase(const DatabaseConfig& cfg);
    ~MySqlDatabase() override;

    std::string driverName() const override { return "mysql"; }
    std::string description() const override;

    std::vector<Row> query(const std::string& sql, const Params& params = {}) override;
    long long execute(const std::string& sql, const Params& params = {}) override;
    long long lastInsertId() override;

    void begin() override;
    void commit() override;
    void rollback() override;

private:
    DatabaseConfig cfg_;
    st_mysql* conn_ = nullptr;
};

#endif  // EPFR_WITH_MYSQL
