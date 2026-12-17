#include "ApiContext.h"

#include "../core/Errors.h"
#include "../core/Util.h"

namespace {

void sendCsv(HttpResponse& res, const CsvFile& file, const char* type = "text/csv; charset=utf-8") {
    res.status = 200;
    res.contentType = type;
    res.body = file.content;
    res.addHeader("Content-Disposition", "attachment; filename=\"" + util::sanitizeFileName(file.filename) + "\"");
    res.addHeader("Cache-Control", "no-store");
}

}  // namespace

void registerReportRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/dashboard", "dashboard.view",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(c.reports.dashboard(user, req.queryValue("from"), req.queryValue("to")));
           });

    addApi(router, ctx, "GET", "/api/reports/sales", "reports.view",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.reports.salesReport(req.queryValue("from"), req.queryValue("to"), req.queryValue("group", "day")));
           });

    addApi(router, ctx, "GET", "/api/reports/inventory", "reports.view",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) { res.json(c.reports.inventoryReport()); });

    // ---- daily sales report ----
    addApi(router, ctx, "GET", "/api/reports/daily", "reports.daily",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.dailyReports.json(req.queryValue("date")));
           });
    // same visibility as the sales list: whoever may see every transaction may see the calendar
    addApi(router, ctx, "GET", "/api/calendar", "calendar.view",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.dailyReports.calendar(req.queryValue("month")));
           });
    // any list on the screen as a PDF; it only formats what the person already sees
    addApi(router, ctx, "POST", "/api/pdf/table", kLoggedIn,
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               sendCsv(res, c.dailyReports.tablePdf(requestBody(req)), "application/pdf");
           });
    addApi(router, ctx, "GET", "/api/calendar-pdf", "calendar.view",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               sendCsv(res, c.dailyReports.calendarPdf(req.queryValue("month")), "application/pdf");
           });
    addApi(router, ctx, "GET", "/api/export/daily-csv", "reports.daily",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               sendCsv(res, c.dailyReports.csv(req.queryValue("date")));
           });
    addApi(router, ctx, "GET", "/api/export/daily-pdf", "reports.daily",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               sendCsv(res, c.dailyReports.pdf(req.queryValue("date")), "application/pdf");
           });

    // ---- CSV exports ----
    addApi(router, ctx, "GET", "/api/export/inventory", "reports.export",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) { sendCsv(res, c.exports.inventory()); });

    addApi(router, ctx, "GET", "/api/export/inventory-report", "reports.export",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) { sendCsv(res, c.exports.inventoryReport()); });

    addApi(router, ctx, "GET", "/api/export/sales-records", "reports.export",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               sendCsv(res, c.exports.salesRecords(req.queryValue("from"), req.queryValue("to")));
           });

    addApi(router, ctx, "GET", "/api/export/transactions", "reports.export",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               sendCsv(res, c.exports.transactions(req.queryValue("from"), req.queryValue("to")));
           });
}
