#pragma once

#include <string>
#include <vector>

#include "../config/AppConfig.h"
#include "../core/Json.h"
#include "../repositories/StaffReportRepository.h"
#include "AuthService.h"

// Report files go to data/reports, which the web server never serves directly: every download
// passes through a permission check.
class StaffReportService {
public:
    StaffReportService(StaffReportRepository& repo, const AppConfig& config) : repo_(repo), config_(config) {}

    // "pdf", "xlsx", "csv", "png", "jpg", or "" when the content is none of these.
    static std::string fileType(const std::string& data);
    // The date a report file states about itself (YYYY-MM-DD), or "" when it cannot be read.
    static std::string dateInFile(const std::string& data, const std::string& type);

    StaffReport submit(const AuthUser& actor, const Json& body);  // { report_date, data (base64), note }
    std::vector<StaffReport> list(const AuthUser& actor);         // own reports unless the user may review
    StaffReport get(const AuthUser& actor, long long id);         // 404 for other people's reports
    std::string path(const StaffReport& r) const;

    // decision: "approved" or "rejected" (a rejection needs a reason). Nobody reviews their own report.
    StaffReport review(const AuthUser& actor, long long id, const Json& body);
    Json notices(const AuthUser& actor);  // unseen results of mine, and reports waiting for my review
    void markSeen(const AuthUser& actor);

private:
    StaffReportRepository& repo_;
    const AppConfig& config_;
};
