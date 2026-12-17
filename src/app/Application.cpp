#include "Application.h"

#include <filesystem>
#include <iostream>
#include <memory>

#include "../config/AppConfig.h"
#include "../controllers/ApiContext.h"
#include "../core/Util.h"
#include "../db/DatabaseFactory.h"
#include "../db/Migrator.h"
#include "../http/HttpServer.h"
#include "../http/Router.h"
#include "../services/DemoSeeder.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string executableDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (n == 0) return ".";
    return fs::path(std::wstring(buf, n)).parent_path().u8string();
#else
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    if (ec) return ".";
    return p.parent_path().string();
#endif
}

// The program can live in the project folder or in build/<config>/, so walk up until web/ shows up.
std::string findRoot(const std::string& explicitRoot) {
    if (!explicitRoot.empty()) return explicitRoot;
    fs::path dir = fs::u8path(executableDir());
    for (int i = 0; i < 5; ++i) {
        if (util::fileExists((dir / "web" / "index.html").u8string())) return dir.u8string();
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return fs::current_path().u8string();
}

bool unsafePath(const std::string& p) {
    return p.find("..") != std::string::npos || p.find('\\') != std::string::npos || p.find('\0') != std::string::npos;
}

void serveStatic(const AppConfig& config, const HttpRequest& req, HttpResponse& res) {
    if (req.method != "GET" && req.method != "HEAD") {
        res.error(405, "Method not allowed.");
        return;
    }
    std::string path = req.path;
    if (path == "/") path = "/index.html";
    if (unsafePath(path)) {
        res.error(400, "Bad path.");
        return;
    }

    std::string file = config.resolvePath("web" + path);

    bool ok = false;
    std::string data = util::readFile(file, &ok);
    if (!ok) {
        res.status = 404;
        res.contentType = "text/plain; charset=utf-8";
        res.body = "Not found";
        return;
    }
    res.status = 200;
    res.contentType = util::mimeType(file);
    res.body = std::move(data);
    res.addHeader("Cache-Control", "no-cache");
}

bool hostAllowed(const HttpRequest& req, int port) {
    std::string host = util::toLower(req.header("host"));
    std::string p = std::to_string(port);
    return host == "127.0.0.1:" + p || host == "localhost:" + p;
}

void printBanner(const AppConfig& config, Database& db, int port) {
    std::cout << "\n  El Paso Firing Range - Inventory Management System\n"
              << "  ---------------------------------------------------\n"
              << "  Database : " << db.description() << "\n";
    if (db.driverName() == "sqlite")
        std::cout << "  NOTE     : running on the local DEMO database (SQLite), not MySQL.\n"
                  << "             To use MySQL, see README.md > Connecting to MySQL / MariaDB.\n";
    std::cout << "  Address  : http://127.0.0.1:" << port << "\n"
              << "  Config   : " << config.configPath() << "\n\n"
              << "  Keep this window open while you use the system. Close it (or press Ctrl+C) to stop.\n\n"
              << std::flush;
}

}  // namespace

int runApplication(const StartupOptions& options) {
    AppConfig config = AppConfig::load(findRoot(options.rootDir));
    if (options.port > 0) config.server.port = options.port;

    if (!util::fileExists(config.resolvePath("web/index.html"))) {
        std::cerr << "Cannot find the web/ folder under " << config.rootDir
                  << ". Run the program from its project folder or pass --root <folder>.\n";
        return 2;
    }

    std::unique_ptr<Database> db;
    try {
        if (options.resetDemo && config.db.driver == "sqlite") {
            std::error_code ec;
            fs::remove(fs::u8path(config.resolvePath(config.db.sqlitePath)), ec);
        }

        db = dbfactory::open(config.db, config);

        if (!dbfactory::schemaPresent(*db)) {
            if (config.db.driver == "sqlite") {
                std::cout << "Creating the demo database...\n";
                dbfactory::installSqliteSchema(*db, config);
            } else {
                std::cerr << "The database '" << config.db.name
                          << "' has no El Paso tables yet.\nImport database/mysql/01_schema.sql with HeidiSQL "
                             "(see README.md), then start the program again.\n";
                return 3;
            }
        }

        int applied = migrator::migrate(*db, config);
        if (applied > 0) std::cout << "Applied " << applied << " database update(s).\n";

        if (config.db.seedDemoWhenEmpty && demo::databaseIsEmpty(*db)) {
            std::cout << "Loading demonstration data (this takes a few seconds)...\n";
            demo::seed(*db);
        }
    } catch (const DbError& e) {
        std::cerr << "\nDatabase problem: " << e.what() << "\n"
                  << "Check config/database.ini (see README.md).\n";
        return 3;
    }

    // First start with an empty MySQL database that has no users: tell the admin what to do.
    if (demo::databaseIsEmpty(*db)) {
        std::cerr << "The database has no user accounts. Import database/mysql/02_sample_data.sql, or set\n"
                     "seed_demo_when_empty = true in config/database.ini to create demo accounts.\n";
        return 3;
    }

    ApiContext context(config, *db);
    Router router;
    registerAuthRoutes(router, context);
    registerCatalogRoutes(router, context);
    registerInventoryRoutes(router, context);
    registerMemberRoutes(router, context);
    registerRentalRoutes(router, context);
    registerStaffReportRoutes(router, context);
    registerChatRoutes(router, context);
    registerNotificationRoutes(router, context);
    registerSalesRoutes(router, context);
    registerReportRoutes(router, context);
    registerUserRoutes(router, context);
    registerRecycleRoutes(router, context);
    registerSettingsRoutes(router, context);

    int port = config.server.port;
    HttpServer server(port, [&](HttpRequest& req, HttpResponse& res) {
        if (!hostAllowed(req, port)) {
            res.error(403, "Unexpected host name.");
            return;
        }
        if (util::startsWith(req.path, "/api/")) {
            if (!router.dispatch(req, res)) res.error(404, "Unknown API call.");
            res.addHeader("Cache-Control", "no-store");
            return;
        }
        if (util::startsWith(req.path, "/uploads/")) {
            context.serveImage(req, res);
            return;
        }
        serveStatic(config, req, res);
    });

    std::string error;
    if (!server.start(error)) {
        std::cerr << error << "\n";
        return 4;
    }

    printBanner(config, *db, port);
    if (options.openWindow && config.server.openWindow) openAppWindow("http://127.0.0.1:" + std::to_string(port));
    server.run();
    return 0;
}
