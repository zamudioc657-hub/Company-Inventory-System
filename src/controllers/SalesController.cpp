#include "ApiContext.h"

#include "../core/Errors.h"
#include "../core/Util.h"

namespace {

SaleFilter filterFromQuery(const HttpRequest& req) {
    SaleFilter f;
    f.from = req.queryValue("from");
    f.to = req.queryValue("to");
    f.search = util::trim(req.queryValue("search"));
    f.status = req.queryValue("status");
    if ((!f.from.empty() && !util::isValidDate(f.from)) || (!f.to.empty() && !util::isValidDate(f.to)))
        throw badRequest("Please enter valid dates.");
    f.limit = 1000;
    return f;
}

Json saleList(const std::vector<Sale>& sales) {
    Json arr = Json::array();
    for (const auto& s : sales) arr.push(toJson(s, false));
    Json j = Json::object();
    j["count"] = static_cast<long long>(arr.size());
    j["sales"] = arr;
    return j;
}

}  // namespace

void registerSalesRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "POST", "/api/sales", "sales.create",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               CheckoutRequest cr = SalesService::parseRequest(requestBody(req));
               Sale sale = c.salesService.checkout(user, cr);
               Json j = Json::object();
               j["sale"] = toJson(sale, true);
               j["company"] = c.salesService.companyInfo();
               res.json(j, 201);
           });

    addApi(router, ctx, "GET", "/api/sales", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               if (!user.can("sales.view_all") && !user.can("sales.view_own"))
                   throw forbidden("You do not have permission to view transactions.");
               res.json(saleList(c.salesService.list(user, filterFromQuery(req))));
           });

    // same visibility rule as the list itself: own transactions unless the user may see all
    addApi(router, ctx, "GET", "/api/history-pdf", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               if (!user.can("sales.view_all") && !user.can("sales.view_own"))
                   throw forbidden("You do not have permission to view transactions.");
               SaleFilter f = filterFromQuery(req);
               std::string text = (f.from.empty() ? "start" : f.from) + " to " + (f.to.empty() ? "today" : f.to) +
                                  (f.status.empty() ? "" : ", status " + f.status) +
                                  (f.search.empty() ? "" : ", search \"" + f.search + "\"");
               // the calendar names its own pages ("Sales Calendar - December 2026"); plain text only, cut to a sensible length
               std::string title = util::trim(req.queryValue("title")).substr(0, 60);
               CsvFile file = c.dailyReports.historyPdf(c.salesService.list(user, f), text, title.empty() ? "SALES HISTORY" : title);
               res.status = 200;
               res.contentType = "application/pdf";
               res.body = file.content;
               res.addHeader("Content-Disposition", "attachment; filename=\"" + file.filename + "\"");
           });

    // product ids from best to least selling, for the quick-pick buttons on the sales page
    addApi(router, ctx, "GET", "/api/quick-picks", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json ids = Json::array();
               for (const auto& p : c.reportData.topProducts("2000-01-01", util::today(), 100))
                   ids.push(Json(p.productId));
               Json j = Json::object();
               j["product_ids"] = ids;
               res.json(j);
           });

    addApi(router, ctx, "GET", "/api/sales/:id", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               if (!user.can("sales.view_all") && !user.can("sales.view_own"))
                   throw forbidden("You do not have permission to view transactions.");
               Json j = Json::object();
               j["sale"] = toJson(c.salesService.get(user, idParam(req)), true);
               j["company"] = c.salesService.companyInfo();
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/sales/:id/payments", "sales.create",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.salesService.addPayment(user, idParam(req), requestBody(req)), true), 201);
           });

    addApi(router, ctx, "POST", "/api/sales/:id/void", "sales.void",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Sale s = c.salesService.voidSale(user, idParam(req), requestBody(req).at("reason").str());
               res.json(toJson(s, true));
           });

    // Receipts are the same records, shown with the company details for printing.
    addApi(router, ctx, "GET", "/api/receipts", "receipts.print",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(saleList(c.salesService.list(user, filterFromQuery(req))));
           });

    addApi(router, ctx, "GET", "/api/receipts/:id", "receipts.print",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["sale"] = toJson(c.salesService.get(user, idParam(req)), true);
               j["company"] = c.salesService.companyInfo();
               res.json(j);
           });
}
