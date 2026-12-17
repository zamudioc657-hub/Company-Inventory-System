#include "ApiContext.h"

#include <iostream>
#include <filesystem>
#include "../services/UploadService.h"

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
            ctx.attaching.clear();
            handler(ctx, user, req, res);
            if (!ctx.attaching.empty() && res.status < 400) {
                for (auto it = ctx.previews.begin(); it != ctx.previews.end(); ++it) {
                    if (it->path == ctx.attaching) {
                        ctx.previews.erase(it);
                        break;
                    }
                }
            }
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

// Upload routes run under dbMutex. A filename alone never grants permission to attach a file.
std::string ApiContext::uploadPreview(const HttpRequest& req, const std::string& scope) {
    auto path = uploads::saveImage(config, requestBody(req).at("data").str());
    if (previews.size() >= 512) previews.pop_front();
    previews.push_back({path, sessionToken(req), scope});
    return path;
}

Json ApiContext::imageBody(const HttpRequest& req, const std::string& scope, long long id) {
    Json body = requestBody(req);
    const bool image = scope == "products" || scope == "categories";
    const std::string field = image ? "image" : "photo";
    const auto path = util::trim(body.at(field).str());
    if (!util::startsWith(path, "uploads/")) return body;

    // Only fixed controller table names are allowed here.
    if (id && (image || scope == "members" || scope == "suppliers")) {
        auto row = db.queryOne("SELECT " + field + " FROM " + scope + " WHERE id = ?", {id});
        if (row && row->str(field) == path) return body;
    }
    for (auto it = previews.begin(); it != previews.end(); ++it) {
        if (it->path == path && it->scope == scope && it->token == sessionToken(req)) {
            // Consume only after the service accepts the form (validation may fail).
            attaching = path;
            return body;
        }
    }
    throw forbidden("Please upload this picture again.");
}

bool ApiContext::mayReadImage(const HttpRequest& req, const std::string& path) {
    // Match every reference, so a shared legacy path inherits the strictest restrictions.
    auto uid = sessions.lookup(sessionToken(req), false);
    auto user = uid ? auth.load(*uid) : std::optional<AuthUser>{};
    bool linked = false, customer = false;
    for (const auto& row : db.query("SELECT customer_type FROM members WHERE photo = ?", {path})) {
        customer = linked = true;
        if (!user || !user->can(row.str("customer_type") == "member" ? "members.view" : "sales.create"))
            return false;
    }
    auto check = [&](const char* sql, const char* permission) {
        if (!db.queryOne(sql, {path})) return true;
        linked = true;
        return user && (!*permission || user->can(permission));
    };
    if (!check("SELECT id FROM categories WHERE image = ?", "categories.view") ||
        !check("SELECT id FROM products WHERE image = ?", "inventory.view") ||
        !check("SELECT id FROM suppliers WHERE photo = ?", "suppliers.view") ||
        !check("SELECT id FROM users WHERE photo = ?", "") ||
        !check("SELECT setting_key FROM system_settings WHERE setting_key = 'chat_group_photo' AND setting_value = ?", "chat.use"))
        return false;
    for (const auto& row : db.query("SELECT id FROM chat_groups WHERE photo = ?", {path})) {
        linked = true;
        if (!user || !user->can("chat.use") ||
            !db.queryOne("SELECT user_id FROM chat_group_members WHERE group_id = ? AND user_id = ?",
                         {row.i64("id"), user->id})) return false;
    }
    if (customer)
        db.execute("INSERT INTO admin_audit (actor_id, action, recorded_at) VALUES (?, ?, ?)",
                   {user->id, req.method + " /uploads/customer-photo", util::nowTimestamp()});
    if (linked) return true;
    if (settings.get("company_logo", "") == path) return true;
    for (const auto& p : previews)
        if (user && p.path == path && p.token == sessionToken(req) && user->can(
                p.scope == "walkins" ? "sales.create" : p.scope == "products" ? "inventory.manage" : p.scope + ".manage"))
            return true;
    return false;
}

void ApiContext::serveImage(const HttpRequest& req, HttpResponse& res) {
    namespace fs = std::filesystem;
    res.addHeader("Cache-Control", "private, no-store");
    res.addHeader("Cross-Origin-Resource-Policy", "same-origin");
    if (req.method != "GET" && req.method != "HEAD") return res.error(405, "Method not allowed.");
    const auto path = req.path.substr(1);
    const auto name = path.substr(8);
    const auto dot = name.find('.');
    if (!dot || dot == std::string::npos || name.size() > 128 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != dot)
        return res.error(404, "Not found");
    const auto ext = name.substr(dot);
    if (ext != ".jpg" && ext != ".png" && ext != ".gif" && ext != ".webp")
        return res.error(404, "Not found");
    {
        std::lock_guard<std::mutex> lock(dbMutex);
        if (!mayReadImage(req, path)) return res.error(404, "Not found");
    }
    const auto file = config.resolvePath("data/" + path);
    const auto target = fs::u8path(file);
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(target, ec)) || ec ||
        fs::file_size(target, ec) > 2 * 1024 * 1024 || ec)
        return res.error(404, "Not found");
    auto bytes = util::readFile(file);
    if (uploads::imageExtension(bytes) != ext) return res.error(404, "Not found");
    res.status = 200;
    res.contentType = util::mimeType(file);
    if (req.method == "GET") res.body = std::move(bytes);
}
