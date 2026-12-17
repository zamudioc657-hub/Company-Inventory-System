#include "ApiContext.h"

void registerSettingsRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/settings/audit", "db.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json entries = Json::array();
               for (const auto& row : c.db.query("SELECT actor_id, action, recorded_at FROM admin_audit ORDER BY id DESC LIMIT 100")) {
                   Json event = Json::object();
                   event["actor_id"] = row.i64("actor_id");
                   event["action"] = row.str("action");
                   event["recorded_at"] = row.str("recorded_at");
                   entries.push(event);
               }
               res.json(entries);
           });
    addApi(router, ctx, "GET", "/api/settings/company", kLoggedIn,
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) { res.json(c.settingsService.company()); });

    addApi(router, ctx, "PUT", "/api/settings/company", "settings.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.settingsService.updateCompany(requestBody(req)));
           });

    addApi(router, ctx, "POST", "/api/settings/logo", "settings.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.settingsService.updateLogo(requestBody(req)));
           });

    addApi(router, ctx, "GET", "/api/settings/database", "db.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) { res.json(c.settingsService.databaseInfo()); });

    addApi(router, ctx, "POST", "/api/settings/database/test", "db.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.settingsService.testConnection(requestBody(req)));
           });

    addApi(router, ctx, "PUT", "/api/settings/database", "db.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(c.settingsService.saveConnection(requestBody(req)));
           });
}
