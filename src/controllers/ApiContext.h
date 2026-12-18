#pragma once
#include <deque>

#include <functional>
#include <mutex>
#include <string>

#include "../config/AppConfig.h"
#include "../db/Database.h"
#include "../repositories/ListPage.h"
#include "../http/HttpTypes.h"
#include "../http/Router.h"
#include "../http/SessionStore.h"
#include "../repositories/CatalogRepository.h"
#include "../repositories/MemberRepository.h"
#include "../repositories/ProductRepository.h"
#include "../repositories/RecycleBin.h"
#include "../repositories/RentalRepository.h"
#include "../repositories/ReportRepository.h"
#include "../services/ChatService.h"
#include "../services/DailyReportService.h"
#include "../services/StaffReportService.h"
#include "../services/RentalService.h"
#include "../repositories/SaleRepository.h"
#include "../repositories/SettingsRepository.h"
#include "../repositories/UserRepository.h"
#include "../services/AuthService.h"
#include "../services/CatalogService.h"
#include "../services/CredentialService.h"
#include "../services/ExportService.h"
#include "../services/InventoryService.h"
#include "../services/MemberService.h"
#include "../services/ReportService.h"
#include "../services/SalesService.h"
#include "../services/SettingsService.h"
#include "../services/UserService.h"

// Everything a controller needs, created once at startup.
class ApiContext {
public:
    ApiContext(AppConfig& config, Database& db);

    AppConfig& config;
    Database& db;
    void audit(long long actor, const std::string& action);

    UserRepository users;
    CatalogRepository catalog;
    ProductRepository products;
    SaleRepository sales;
    MemberRepository memberData;
    SettingsRepository settings;
    ReportRepository reportData;

    AuthService auth;
    UserService userService;
    InventoryService inventory;
    CatalogService catalogService;
    MemberService memberService;
    SalesService salesService;
    ReportService reports;
    ExportService exports;
    SettingsService settingsService;

    RentalRepository rentalData{db};
    RentalService rentalService{rentalData, sales};

    DailyReportService dailyReports{reportData, sales, settings};

    StaffReportRepository staffReportData{db};
    StaffReportService staffReports{staffReportData, config};

    ChatRepository chatData{db};
    ChatService chat{chatData, config};

    NotificationRepository noticeData{db};
    CredentialService credentials{users, noticeData, auth, config};

    SessionStore sessions;

    // Accessed under dbMutex. Pending previews expire with their session or eviction.
    struct Preview { std::string path, token, scope; };
    std::deque<Preview> previews;
    std::string attaching;
    std::string uploadPreview(const HttpRequest& req, const std::string& scope);
    Json imageBody(const HttpRequest& req, const std::string& scope, long long id = 0);
    bool mayReadImage(const HttpRequest& req, const std::string& path);
    void serveImage(const HttpRequest& req, HttpResponse& res);
    std::mutex dbMutex;  // one connection, so one request at a time touches the database
};

using ApiHandler = std::function<void(ApiContext&, const AuthUser&, HttpRequest&, HttpResponse&)>;

constexpr const char* kPublic = "-";     // no login needed
constexpr const char* kLoggedIn = "";    // any logged-in user

// Registers a route that is wrapped with: login check, permission check, database lock
// and translation of exceptions into JSON error responses.
void addApi(Router& router, ApiContext& ctx, const std::string& method, const std::string& pattern,
            const std::string& permission, ApiHandler handler);

// Request helpers
void readPage(const HttpRequest& req, ListPage& options);
void addPage(Json& result, const ListPage& options);
Json requestBody(const HttpRequest& req);
long long idParam(const HttpRequest& req, const char* name = "id");
std::string sessionToken(const HttpRequest& req);
Json userSummary(ApiContext& ctx, const AuthUser& user);  // user + permissions + app info + company

void registerAuthRoutes(Router& router, ApiContext& ctx);
void registerCatalogRoutes(Router& router, ApiContext& ctx);
void registerInventoryRoutes(Router& router, ApiContext& ctx);
void registerMemberRoutes(Router& router, ApiContext& ctx);
void registerRentalRoutes(Router& router, ApiContext& ctx);
void registerStaffReportRoutes(Router& router, ApiContext& ctx);
void registerChatRoutes(Router& router, ApiContext& ctx);
void registerNotificationRoutes(Router& router, ApiContext& ctx);
void registerSalesRoutes(Router& router, ApiContext& ctx);
void registerReportRoutes(Router& router, ApiContext& ctx);
void registerUserRoutes(Router& router, ApiContext& ctx);
void registerSettingsRoutes(Router& router, ApiContext& ctx);
void registerRecycleRoutes(Router& router, ApiContext& ctx);
