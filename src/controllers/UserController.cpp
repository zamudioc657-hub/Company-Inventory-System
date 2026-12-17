#include "ApiContext.h"

#include "../core/Errors.h"

void registerUserRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/users", "users.view",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json arr = Json::array();
               for (const auto& u : c.userService.list()) arr.push(toJson(u));
               Json j = Json::object();
               j["users"] = arr;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/users", "users.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.userService.create(user, requestBody(req))), 201);
           });

    addApi(router, ctx, "PUT", "/api/users/:id", "users.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               auto updated = c.userService.update(user, idParam(req), requestBody(req));
               if (updated.status != "active") c.sessions.revoke(updated.id);
               res.json(toJson(updated));
           });

    addApi(router, ctx, "POST", "/api/users/:id/password", "users.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.userService.resetPassword(user, idParam(req), requestBody(req).at("password").str());
               c.sessions.revoke(idParam(req));
               c.credentials.forget(idParam(req));
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    addApi(router, ctx, "DELETE", "/api/users/:id", "users.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               bool deleted = c.userService.remove(user, idParam(req));
               c.sessions.revoke(idParam(req));
               Json j = Json::object();
               j["deleted"] = deleted;
               j["message"] = deleted ? "User deleted." : "This user has sales or stock history, so the account was disabled instead of deleted.";
               res.json(j);
           });

    addApi(router, ctx, "GET", "/api/roles", "users.view",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json j = c.userService.rolesAndPermissions();
               Json toggle = Json::array();
               for (const auto& code : UserService::adminCanToggle()) toggle.push(code);
               j["admin_can_toggle"] = toggle;
               res.json(j);
           });

    // roles.limited is the Admin's entry; the service lets only roles.manage (Super Admin) go beyond the Staff list
    addApi(router, ctx, "PUT", "/api/roles/:id/permissions", "roles.limited",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json body = requestBody(req);
               std::vector<std::string> codes;
               for (const auto& item : body.at("permissions").items()) codes.push_back(item.str());
               c.userService.setRolePermissions(user, idParam(req), codes);
               res.json(c.userService.rolesAndPermissions());
           });
}
