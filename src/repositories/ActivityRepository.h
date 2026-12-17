#pragma once

#include <string>
#include <vector>

#include "../db/Database.h"

struct AttendanceDay {
    std::string date, firstIn, lastOut;  // lastOut may be empty (no sign-out that day)
    long long signIns = 0;
};

struct ActivityEntry {
    std::string at, kind, text;
    std::string link;  // page (and record) where the full details are, e.g. #/history?open=12
};

struct AccountRecord {
    std::string username, email, status, createdAt, lastLogin;
    long long sales = 0, salesCents = 0, voids = 0, reports = 0, lateReports = 0, rejectedReports = 0;
    std::vector<AttendanceDay> attendance;  // newest day first
    std::vector<ActivityEntry> recent;      // latest transactions, voids and report submissions
};

// Sign-in log and the account summary, shown to the user themself and to the Super Admin.
class ActivityRepository {
public:
    explicit ActivityRepository(Database& db) : db_(db) {}

    void log(long long userId, const std::string& event);  // "in" or "out"
    std::string joinedAt(long long userId);
    AccountRecord record(long long userId);

private:
    Database& db_;
};
