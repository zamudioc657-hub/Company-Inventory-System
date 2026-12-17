#include "ApiContext.h"

#include <iostream>

#include "../core/Errors.h"
#include "../core/Util.h"

ApiContext::ApiContext(AppConfig& cfg, Database& database)
    : config(cfg),
      db(database),
      users(database),
      catalog(database),
      products(database),
      sales(database),
      memberData(database),
      settings(database),
      reportData(database),
      auth(users),
      userService(users),
      inventory(database, products, catalog),
      catalogService(catalog),
      memberService(memberData, sales),
      salesService(database, products, sales, settings),
      reports(reportData, products),
      exports(products, sales),
      settingsService(settings, cfg, database) {}

std::string sessionToken(const HttpRequest& req) {
    auto it = req.cookies.find("epfr_sid");
    return it == req.cookies.end() ? "" : it->second;
}

Json requestBody(const HttpRequest& req) {
    if (util::trim(req.body).empty()) return Json::object();
    try {
        Json j = Json::parse(req.body);
        if (!j.isObject()) throw badRequest("The request data is not valid.");
        return j;
    } catch (const JsonError&) {
        throw badRequest("The request data is not valid.");
    }
}

long long idParam(const HttpRequest& req, const char* name) {
    auto it = req.params.find(name);
    long long id = it == req.params.end() ? 0 : util::parseInt(it->second, 0);
    if (id <= 0) throw badRequest("Invalid id.");
    return id;
}

Json userSummary(ApiContext& ctx, const AuthUser& user) {
    Json j = Json::object();
    Json u = Json::object();
    u["id"] = user.id;
    u["username"] = user.username;
    u["full_name"] = user.fullName;
    u["photo"] = user.photo;
    u["role"] = user.roleCode;
    u["role_name"] = user.roleName;
    j["user"] = u;

    Json perms = Json::array();
    for (const auto& p : user.permissions) perms.push(p);
    j["permissions"] = perms;
    j["app"] = ctx.settingsService.appInfo();
    j["company"] = ctx.settingsService.company();
    return j;
}

void addApi(Router& router, ApiContext& ctx, const std::string& method, const std::string& pattern,
            const std::string& permission, ApiHandler handler) {
    router.add(method, pattern, [&ctx, permission, handler, pattern](HttpRequest& req, HttpResponse& res) {
        try {
            // A custom header on anything that changes data. Browsers will not add it to
            // cross-site form posts, which keeps other web pages from driving the app.
            if (req.method != "GET" && req.header("x-epfr") != "1") throw forbidden("Request was blocked.");

            std::lock_guard<std::mutex> lock(ctx.dbMutex);

            AuthUser user;
            if (permission != kPublic) {
                auto uid = ctx.sessions.lookup(sessionToken(req), req.queryValue("background") != "1");
                if (!uid) throw unauthorized("Please sign in.");
                auto loaded = ctx.auth.load(*uid);
                if (!loaded) {
                    ctx.sessions.destroy(sessionToken(req));
                    throw unauthorized("Your session has ended. Please sign in again.");
                }
                user = *loaded;
                ctx.chatData.touch(user.id, util::nowTimestamp());
                if (!permission.empty() && !user.can(permission))
                    throw forbidden("You do not have permission to do that.");
            }
            handler(ctx, user, req, res);
            if (user.id && req.method != "GET" && res.status < 400) {
                // Never record request bodies, query strings, cookies or raw paths.
                try {
                    ctx.db.execute("INSERT INTO admin_audit (actor_id, action, recorded_at) VALUES (?, ?, ?)",
                                   {user.id, req.method + " " + pattern, util::nowTimestamp()});
                } catch (const DbError&) {
                    // Retrying an already completed write could duplicate it.
                    res.addHeader("X-EPFR-Audit", "failed");
                    std::cerr << "[audit] Could not record completed action" << std::endl;
                }
            }
        } catch (const AppError& e) {
            res = HttpResponse();
            res.error(e.status(), e.what());
        } catch (const DbError& e) {
            std::cerr << "[database] " << "Request failed" << std::endl;
            res = HttpResponse();
            res.error(500, "The database could not complete that action. Details were written to the console.");
        } catch (const JsonError&) {
            res = HttpResponse();
            res.error(400, "The request data is not valid.");
        } catch (const std::exception& e) {
            std::cerr << "[error] " << "Request failed" << std::endl;
            res = HttpResponse();
            res.error(500, "Something went wrong on our side.");
        }
    });
}
