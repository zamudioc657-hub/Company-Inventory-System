#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"
#include "../models/Models.h"

class StaffReportRepository {
public:
    explicit StaffReportRepository(Database& db) : db_(db) {}

    Database& database() { return db_; }  // for notifications about report events
    bool sameFileSubmitted(long long userId, const std::string& date, const std::string& hash);
    long long insert(const StaffReport& r, const std::string& now);
    std::optional<StaffReport> findById(long long id);
    std::vector<StaffReport> list(long long userId);  // 0 = everyone

    // "submitted" or "approved" report of that person for that date, "" if there is none.
    std::string openStatus(long long userId, const std::string& date);
    long long lastRejected(long long userId, const std::string& date);  // 0 = none
    void review(long long id, const std::string& status, long long reviewer, const std::string& reason,
                const std::string& now);
    long long unseenResults(long long userId);
    long long pendingFromOthers(long long userId, bool includeAdminReports);
    void markSeen(long long userId);

private:
    Database& db_;
};
