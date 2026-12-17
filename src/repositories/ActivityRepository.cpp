#include "ActivityRepository.h"

#include <algorithm>

#include "../core/Util.h"

void ActivityRepository::log(long long userId, const std::string& event) {
    db_.execute("INSERT INTO sign_in_log (user_id, event, at) VALUES (?, ?, ?)", {userId, event, util::nowTimestamp()});
}

std::string ActivityRepository::joinedAt(long long userId) {
    auto rows = db_.query("SELECT created_at FROM users WHERE id = ?", {userId});
    return rows.empty() ? "" : rows.front().str("created_at");
}

AccountRecord ActivityRepository::record(long long userId) {
    AccountRecord a;
    for (const auto& r : db_.query("SELECT username, email, status, created_at, last_login FROM users WHERE id = ?", {userId})) {
        a.username = r.str("username");
        a.email = r.str("email");
        a.status = r.str("status");
        a.createdAt = r.str("created_at");
        a.lastLogin = r.str("last_login");
    }
    for (const auto& r : db_.query("SELECT COUNT(*) AS n, COALESCE(SUM(total_amount), 0) AS total FROM sales "
                                   "WHERE user_id = ? AND status = 'completed'",
                                   {userId})) {
        a.sales = r.i64("n");
        a.salesCents = r.cents("total");
    }
    a.voids = db_.scalarInt("SELECT COUNT(*) AS v FROM sales WHERE voided_by = ?", {userId});
    a.reports = db_.scalarInt("SELECT COUNT(*) AS v FROM staff_reports WHERE user_id = ?", {userId});
    a.lateReports = db_.scalarInt("SELECT COUNT(*) AS v FROM staff_reports WHERE user_id = ? AND late_reason <> ''", {userId});
    a.rejectedReports = db_.scalarInt("SELECT COUNT(*) AS v FROM staff_reports WHERE user_id = ? AND status = 'rejected'", {userId});

    for (const auto& r : db_.query("SELECT id, created_at, transaction_no, status FROM sales WHERE user_id = ? ORDER BY id DESC LIMIT 30",
                                   {userId}))
        a.recent.push_back({r.str("created_at"), "Transaction",
                            r.str("transaction_no") + (r.str("status") == "voided" ? " (voided later)" : ""),
                            "#/history?open=" + r.str("id")});
    for (const auto& r : db_.query("SELECT id, voided_at, transaction_no FROM sales WHERE voided_by = ? ORDER BY voided_at DESC LIMIT 30",
                                   {userId}))
        a.recent.push_back({r.str("voided_at"), "Voided a transaction", r.str("transaction_no"), "#/history?open=" + r.str("id")});
    for (const auto& r : db_.query("SELECT submitted_at, report_date, status FROM staff_reports WHERE user_id = ? "
                                   "ORDER BY id DESC LIMIT 30",
                                   {userId}))
        a.recent.push_back({r.str("submitted_at"), "Report submitted", "for " + r.str("report_date") + " - " + r.str("status"), "#/submissions"});
    std::stable_sort(a.recent.begin(), a.recent.end(), [](const ActivityEntry& x, const ActivityEntry& y) { return x.at > y.at; });
    if (a.recent.size() > 30) a.recent.resize(30);

    // grouped here rather than in SQL so SQLite and MySQL behave the same
    for (const auto& r : db_.query("SELECT event, at FROM sign_in_log WHERE user_id = ? ORDER BY id DESC LIMIT 500", {userId})) {
        std::string at = r.str("at"), date = at.substr(0, 10);
        if (a.attendance.empty() || a.attendance.back().date != date) a.attendance.push_back({date, "", "", 0});
        AttendanceDay& day = a.attendance.back();
        if (r.str("event") == "in") {
            day.firstIn = at;  // walking backwards, so the earliest wins
            ++day.signIns;
        } else if (day.lastOut.empty()) {
            day.lastOut = at;
        }
    }
    return a;
}
