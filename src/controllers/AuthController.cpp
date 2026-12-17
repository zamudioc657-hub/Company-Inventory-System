#include "ApiContext.h"

#include "../core/Errors.h"
#include "../core/Util.h"
#include "../repositories/ActivityRepository.h"

void registerAuthRoutes(Router& router, ApiContext& ctx) {
    // what the login screen needs before anyone has signed in
    addApi(router, ctx, "GET", "/api/app-info", kPublic,
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json j = c.settingsService.appInfo();
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/login", kPublic,
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json body = requestBody(req);
               AuthUser user = c.auth.login(body.at("username").str(), body.at("password").str(), &c.dbMutex);
               c.credentials.signedIn(user.id);
               std::string token = c.sessions.create(user.id);
               ActivityRepository(c.db).log(user.id, "in");
               res.addHeader("Set-Cookie", "epfr_sid=" + token + "; Path=/; HttpOnly; SameSite=Strict");
               res.json(userSummary(c, user));
           });

    addApi(router, ctx, "POST", "/api/logout", kPublic,
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               if (auto uid = c.sessions.lookup(sessionToken(req))) {
                   ActivityRepository(c.db).log(*uid, "out");
                   c.chatData.signedOut(*uid, util::nowTimestamp());
               }
               c.sessions.destroy(sessionToken(req));
               res.addHeader("Set-Cookie", "epfr_sid=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    addApi(router, ctx, "GET", "/api/me", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) { res.json(userSummary(c, user)); });

    addApi(router, ctx, "POST", "/api/me/password", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json body = requestBody(req);
               c.userService.changeOwnPassword(user, body.at("current_password").str(), body.at("new_password").str());
               c.sessions.revoke(user.id, sessionToken(req));
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    // the signed-in user's own PIN and password only: there is no user id in these routes
    addApi(router, ctx, "GET", "/api/me/security", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               Json j = Json::object();
               j["has_pin"] = c.credentials.hasPin(user.id);
               j["password_available"] = false;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/me/pin", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json body = requestBody(req);
               c.credentials.setPin(user.id, body.at("password").str(), body.at("pin").str());
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

}
