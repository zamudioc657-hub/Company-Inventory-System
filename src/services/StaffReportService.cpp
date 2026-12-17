#include "StaffReportService.h"

#include <filesystem>

#include "../core/Crypto.h"
#include "../core/Errors.h"
#include "../core/Util.h"
#include "../repositories/NotificationRepository.h"
#include "UploadService.h"
#include "Validation.h"

namespace {

const size_t kMaxReportBytes = 2 * 1024 * 1024;

bool plainTextTable(const std::string& data) {
    for (unsigned char c : data)
        if (c < 0x20 && c != '\r' && c != '\n' && c != '\t') return false;
    return data.find_first_of(",;") != std::string::npos && data.find('<') != 0 && data.compare(0, 2, "MZ") != 0;
}

// The date written after `marker`, as YYYY-MM-DD, or "".
std::string dateAfter(const std::string& text, const std::string& marker) {
    for (size_t p = text.find(marker); p != std::string::npos; p = text.find(marker, p + 1)) {
        const size_t d = p + marker.size();
        if (d + 10 <= text.size() && util::isValidDate(text.substr(d, 10))) return text.substr(d, 10);
    }
    return "";
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The PDF made in the browser paints the page as a picture and keeps its text as invisible /ActualText strings
// (UTF-16, hex). Only the plain letters and digits are kept, which is all a date needs.
std::string actualText(const std::string& pdf) {
    std::string out;
    const std::string tag = "/ActualText <";
    for (size_t p = pdf.find(tag); p != std::string::npos; p = pdf.find(tag, p + 1)) {
        const size_t start = p + tag.size();
        const size_t end = pdf.find('>', start);
        if (end == std::string::npos) break;
        for (size_t i = start; i + 3 < end; i += 4) {
            int hi = hexValue(pdf[i]) * 16 + hexValue(pdf[i + 1]);
            int lo = hexValue(pdf[i + 2]) * 16 + hexValue(pdf[i + 3]);
            if (hi == 0 && lo > 0 && lo < 128) out += static_cast<char>(lo);
        }
        out += '\n';
    }
    return out;
}

}  // namespace

// Only files made by this system state their date in a way that can be read (the daily report as CSV or PDF).
// Excel files, pictures and other PDFs give "", which means "could not be checked", not "wrong".
std::string StaffReportService::dateInFile(const std::string& data, const std::string& type) {
    if (type == "csv") return dateAfter(data.substr(0, 2048), "Daily sales report,");
    if (type != "pdf") return "";
    std::string found = dateAfter(data, "DAILY SALES REPORT - ");  // written by the server
    return found.empty() ? dateAfter(actualText(data), "Report date: ") : found;  // or by the browser
}

// Decided from the content only: the browser's file name and type are never trusted.
std::string StaffReportService::fileType(const std::string& data) {
    if (data.compare(0, 5, "%PDF-") == 0) return "pdf";
    if (data.compare(0, 4, "PK\x03\x04") == 0) return data.find("xl/") != std::string::npos ? "xlsx" : "";
    std::string image = uploads::imageExtension(data);
    if (image == ".png") return "png";
    if (image == ".jpg") return "jpg";
    if (!image.empty()) return "";
    return plainTextTable(data) ? "csv" : "";
}

std::string StaffReportService::path(const StaffReport& r) const {
    return config_.resolvePath("data/reports/" + r.fileName);
}

StaffReport StaffReportService::submit(const AuthUser& actor, const Json& body) {
    StaffReport r;
    r.userId = actor.id;
    r.reportDate = util::trim(body.at("report_date").str());
    if (!util::isValidDate(r.reportDate)) throw badRequest("Choose the sales date.");
    if (r.reportDate > util::today()) throw badRequest("The sales date cannot be in the future.");
    r.note = validate::text(body, "note", "Note", 255, false);

    std::string data = util::base64Decode(body.at("data").str());
    if (data.empty()) throw badRequest("Choose the report file.");
    if (data.size() > kMaxReportBytes) throw badRequest("The file is larger than 2 MB.");
    r.fileType = fileType(data);
    if (r.fileType.empty()) throw badRequest("Only PDF, Excel (.xlsx), CSV, JPG or PNG files are accepted.");
    r.fileSize = static_cast<long long>(data.size());
    // the date inside the file, where it can be read, must be the sales date chosen on the form
    const std::string inFile = dateInFile(data, r.fileType);
    if (!inFile.empty() && inFile != r.reportDate)
        throw badRequest("This file is for " + inFile + ", but the Sales date is " + r.reportDate +
                         ". Choose the matching Sales date or the right file.");
    r.dateCheck = inFile.empty() ? "unchecked" : "matched";
    r.fileHash = crypto::toHex(crypto::sha256(data));
    if (repo_.sameFileSubmitted(actor.id, r.reportDate, r.fileHash))
        throw conflict("You already submitted this exact file for " + r.reportDate + ".");

    // one live report per person and date; a new one is only a correction after a rejection
    std::string open = repo_.openStatus(actor.id, r.reportDate);
    if (open == "submitted") throw conflict("A report for " + r.reportDate + " is already waiting for review.");
    if (open == "approved") throw conflict("The report for " + r.reportDate + " is already approved.");
    r.replacesId = repo_.lastRejected(actor.id, r.reportDate);

    // a report is due on its sales date; correcting a rejected one is not counted as late
    if (r.reportDate < util::today() && r.replacesId == 0) {
        r.lateReason = validate::text(body, "late_reason", "Reason for the late submission", 255, false);
        if (r.lateReason.size() < 5) throw badRequest("Explain why this report is submitted late.");
    }

    r.fileName = util::randomHex(16) + "." + r.fileType;
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::u8path(config_.resolvePath("data/reports")), ignored);
    if (!util::writeFile(path(r), data)) throw AppError(500, "The file could not be saved.");
    r.status = "submitted";
    long long id = repo_.insert(r, util::nowTimestamp());
    // an Admin reports to the Super Admin (the only holder of roles.manage); Staff report to every reviewer
    NotificationRepository(repo_.database())
        .addForPermission(actor.roleCode == "admin" ? "roles.manage" : "reports.review", actor.id, "report",
                          actor.fullName + " submitted a sales report for " + r.reportDate + (r.lateReason.empty() ? "" : " (late)"),
                          "#/submissions?open=" + std::to_string(id));
    return *repo_.findById(id);
}

std::vector<StaffReport> StaffReportService::list(const AuthUser& actor) {
    return repo_.list(actor.can("reports.review") ? 0 : actor.id);
}

StaffReport StaffReportService::get(const AuthUser& actor, long long id) {
    auto r = repo_.findById(id);
    if (!r || (r->userId != actor.id && !actor.can("reports.review"))) throw notFound("Report not found.");
    return *r;
}

StaffReport StaffReportService::review(const AuthUser& actor, long long id, const Json& body) {
    if (!actor.can("reports.review")) throw forbidden("You do not have permission to review reports.");
    StaffReport r = get(actor, id);
    if (r.userId == actor.id) throw forbidden("Another Admin has to review your own report.");
    if (r.submitterRole == "admin" && !actor.isSuperAdmin()) throw forbidden("A report from an Admin is reviewed by the Super Admin.");
    if (r.status != "submitted") throw conflict("This report was already " + r.status + ".");

    std::string decision = body.at("decision").str();
    if (decision != "approved" && decision != "rejected") throw badRequest("Choose approve or reject.");
    std::string reason = validate::text(body, "reason", "Reason", 255, false);
    if (decision == "rejected" && reason.size() < 3) throw badRequest("Enter the reason for rejecting the report.");

    repo_.review(id, decision, actor.id, reason, util::nowTimestamp());
    NotificationRepository(repo_.database())
        .add(r.userId, "review",
             "Your report for " + r.reportDate + " was " + decision + (decision == "rejected" ? ": " + reason : ""),
             "#/submissions?open=" + std::to_string(id));
    return get(actor, id);
}

Json StaffReportService::notices(const AuthUser& actor) {
    Json j = Json::object();
    j["results"] = repo_.unseenResults(actor.id);
    j["to_review"] = actor.can("reports.review") ? repo_.pendingFromOthers(actor.id, actor.isSuperAdmin()) : 0LL;
    return j;
}

void StaffReportService::markSeen(const AuthUser& actor) { repo_.markSeen(actor.id); }
