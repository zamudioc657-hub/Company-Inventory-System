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
               auto created = c.userService.create(user, requestBody(req));
               c.audit(user.id, "POST /api/users #" + std::to_string(created.id) + " role=" + created.roleCode);
               res.json(toJson(created), 201);
           });

    addApi(router, ctx, "PUT", "/api/users/:id", "users.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               auto before = c.users.findById(idParam(req));
               auto updated = c.userService.update(user, idParam(req), requestBody(req));
               if (before && (before->roleCode != updated.roleCode || before->status != updated.status))
                   c.audit(user.id, "ACCOUNT #" + std::to_string(updated.id) + " " + before->roleCode + "/" +
                           before->status + " -> " + updated.roleCode + "/" + updated.status);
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
               const auto& permissions = body.at("permissions");
               if (!permissions.isArray()) throw badRequest("Permissions must be an array of permission codes.");
               for (const auto& item : permissions.items()) {
                   if (!item.isString() || item.str().empty()) throw badRequest("Invalid permission code.");
                   codes.push_back(item.str());
               }
               const auto id = idParam(req);
               auto previous = c.users.permissionsForRole(id);
               c.userService.setRolePermissions(user, id, codes);
               auto saved = c.users.permissionsForRole(id);
               const std::set<std::string> before(previous.begin(), previous.end()), after(saved.begin(), saved.end());
               const auto role = "ROLE #" + std::to_string(id);
               for (const auto& code : before)
                   if (!after.count(code)) c.audit(user.id, role + " REVOKE " + code);
               for (const auto& code : after)
                   if (!before.count(code)) c.audit(user.id, role + " GRANT " + code);
               res.json(c.userService.rolesAndPermissions());
           });
}
