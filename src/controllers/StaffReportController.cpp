#include "ApiContext.h"

#include "../core/Errors.h"
#include "../core/Util.h"

void registerStaffReportRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/staff-reports", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               if (!user.can("reports.submit") && !user.can("reports.review"))
                   throw forbidden("You do not have permission to view reports.");
               Json arr = Json::array();
               for (const auto& r : c.staffReports.list(user)) arr.push(toJson(r));
               Json j = Json::object();
               j["reports"] = arr;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/staff-reports", "reports.submit",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.staffReports.submit(user, requestBody(req))), 201);
           });

    addApi(router, ctx, "POST", "/api/staff-reports/:id/review", "reports.review",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.staffReports.review(user, idParam(req), requestBody(req))));
           });

    // each user only ever sees and clears their own notices
    addApi(router, ctx, "GET", "/api/report-notices", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               res.json(c.staffReports.notices(user));
           });
    addApi(router, ctx, "POST", "/api/report-notices/seen", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               c.staffReports.markSeen(user);
               res.json(c.staffReports.notices(user));
           });

    addApi(router, ctx, "GET", "/api/staff-reports/:id/file", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               if (!user.can("reports.submit") && !user.can("reports.review"))
                   throw forbidden("You do not have permission to view reports.");
               StaffReport r = c.staffReports.get(user, idParam(req));
               bool ok = false;
               std::string data = util::readFile(c.staffReports.path(r), &ok);
               if (!ok) throw notFound("The stored file is missing.");
               res.status = 200;
               // only PDF and pictures may be shown in the browser; everything else is always saved
               bool view = req.queryValue("view") == "1" && (r.fileType == "pdf" || r.fileType == "png" || r.fileType == "jpg" || r.fileType == "csv");
               res.contentType = !view ? "application/octet-stream" : util::mimeType("x." + r.fileType);
               if (view && r.fileType == "pdf") res.contentType = "application/pdf";
               if (view && r.fileType == "csv") res.contentType = "text/plain; charset=utf-8";  // shown as plain text
               res.body = std::move(data);
               res.addHeader("Content-Disposition", std::string(view ? "inline" : "attachment") + "; filename=\"sales-report-" + r.reportDate + "-" +
                                                        std::to_string(r.id) + "." + r.fileType + "\"");
               res.addHeader("X-Content-Type-Options", "nosniff");
           });
}
