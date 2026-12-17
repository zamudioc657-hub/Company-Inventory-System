#include "StaffReportRepository.h"

namespace {

const char* kSelect =
    "SELECT r.id, r.user_id, r.report_date, r.file_name, r.file_type, r.file_size, r.file_hash, r.note, r.status, "
    "r.submitted_at, r.reviewed_at, r.review_reason, r.result_seen, r.replaces_id, r.late_reason, r.date_check, u.full_name AS staff, "
    "sr.code AS submitter_role, v.full_name AS reviewer FROM staff_reports r JOIN users u ON u.id = r.user_id "
    "JOIN roles sr ON sr.id = u.role_id "
    "LEFT JOIN users v ON v.id = r.reviewed_by ";

StaffReport fromRow(const Row& r) {
    StaffReport s;
    s.id = r.i64("id");
    s.userId = r.i64("user_id");
    s.staffName = r.str("staff");
    s.reportDate = r.str("report_date");
    s.fileName = r.str("file_name");
    s.fileType = r.str("file_type");
    s.fileSize = r.i64("file_size");
    s.fileHash = r.str("file_hash");
    s.note = r.str("note");
    s.status = r.str("status");
    s.submittedAt = r.str("submitted_at");
    s.reviewerName = r.str("reviewer");
    s.reviewedAt = r.str("reviewed_at");
    s.reviewReason = r.str("review_reason");
    s.resultSeen = r.i64("result_seen") != 0;
    s.replacesId = r.i64("replaces_id");
    s.lateReason = r.str("late_reason");
    s.dateCheck = r.str("date_check");
    s.submitterRole = r.str("submitter_role");
    return s;
}

}  // namespace

bool StaffReportRepository::sameFileSubmitted(long long userId, const std::string& date, const std::string& hash) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM staff_reports WHERE user_id = ? AND report_date = ? AND file_hash = ?",
                         {userId, date, hash}) > 0;
}

long long StaffReportRepository::insert(const StaffReport& r, const std::string& now) {
    db_.execute(
        "INSERT INTO staff_reports (user_id, report_date, file_name, file_type, file_size, file_hash, note, status, "
        "submitted_at, replaces_id, late_reason, date_check) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
        {r.userId, r.reportDate, r.fileName, r.fileType, r.fileSize, r.fileHash, r.note, r.status, now,
         r.replacesId > 0 ? DbValue(r.replacesId) : DbValue(), r.lateReason, r.dateCheck});
    return db_.lastInsertId();
}

std::optional<StaffReport> StaffReportRepository::findById(long long id) {
    auto rows = db_.query(std::string(kSelect) + "WHERE r.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return fromRow(rows.front());
}

std::vector<StaffReport> StaffReportRepository::list(long long userId) {
    std::string sql = kSelect;
    Params p;
    if (userId > 0) {
        sql += "WHERE r.user_id = ? ";
        p.push_back(userId);
    }
    sql += "ORDER BY r.submitted_at DESC, r.id DESC LIMIT 500";
    std::vector<StaffReport> out;
    for (const auto& row : db_.query(sql, p)) out.push_back(fromRow(row));
    return out;
}

std::string StaffReportRepository::openStatus(long long userId, const std::string& date) {
    auto rows = db_.query("SELECT status FROM staff_reports WHERE user_id = ? AND report_date = ? AND status <> 'rejected' LIMIT 1",
                          {userId, date});
    return rows.empty() ? "" : rows.front().str("status");
}

long long StaffReportRepository::lastRejected(long long userId, const std::string& date) {
    return db_.scalarInt("SELECT COALESCE(MAX(id), 0) AS v FROM staff_reports WHERE user_id = ? AND report_date = ? "
                         "AND status = 'rejected'",
                         {userId, date});
}

void StaffReportRepository::review(long long id, const std::string& status, long long reviewer, const std::string& reason,
                                   const std::string& now) {
    db_.execute("UPDATE staff_reports SET status = ?, reviewed_by = ?, reviewed_at = ?, review_reason = ?, result_seen = 0 "
                "WHERE id = ? AND status = 'submitted'",
                {status, reviewer, now, reason, id});
}

long long StaffReportRepository::unseenResults(long long userId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM staff_reports WHERE user_id = ? AND result_seen = 0", {userId});
}

// A report from an Admin is for the Super Admin only, so other Admins do not count it as waiting for them.
long long StaffReportRepository::pendingFromOthers(long long userId, bool includeAdminReports) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM staff_reports r JOIN users u ON u.id = r.user_id "
                         "JOIN roles sr ON sr.id = u.role_id WHERE r.status = 'submitted' AND r.user_id <> ? "
                         "AND (? = 1 OR sr.code <> 'admin')",
                         {userId, includeAdminReports ? 1LL : 0LL});
}

void StaffReportRepository::markSeen(long long userId) {
    db_.execute("UPDATE staff_reports SET result_seen = 1 WHERE user_id = ?", {userId});
}
