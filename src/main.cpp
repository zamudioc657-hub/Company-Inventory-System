
#include <windows.h>
#include <WebView2.h>
#include <wrl.h>

#include <cstdio>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

#include <memory>

#include "application/ProductService.h"
#include "application/AuthenticationService.h"
#include "application/PasswordHasher.h"
#include "application/CategoryService.h"
#include "application/DashboardService.h"
#include "application/SupplierService.h"
#include "application/StockMovementService.h"
#include "application/PurchaseOrderService.h"
#include "application/ReportService.h"
#include "application/AuditService.h"
#include "application/ApplicationLogger.h"
#include "application/AssignmentService.h"
#include "application/NotificationService.h"
#include "application/FirearmService.h"
#include "application/CustomerService.h"
#include "application/SystemAdministrationService.h"
#include "application/SystemSettingsService.h"
#include "data/ReportRepository.h"
#include "data/AuditRepository.h"
#include "data/AssignmentRepository.h"
#include "data/NotificationRepository.h"
#include "data/DatabaseHealthRepository.h"
#include "data/DatabaseBackupRepository.h"
#include "data/FileSystemSettingsRepository.h"
#include "desktop/AuditActions.h"
#include "desktop/AssignmentActions.h"
#include "desktop/NotificationActions.h"
#include "desktop/SystemAdministrationActions.h"
#include "desktop/SystemSettingsActions.h"
#include "desktop/ReportActions.h"
#include "data/CategoryRepository.h"
#include "data/DashboardRepository.h"
#include "data/DatabaseConnection.h"
#include "data/UserRepository.h"
#include "data/ProductRepository.h"
#include "data/SupplierRepository.h"
#include "data/StockMovementRepository.h"
#include "data/PurchaseOrderRepository.h"
#include "data/FirearmRepository.h"
#include "data/CustomerRepository.h"
#include "desktop/Actions.h"
#include "desktop/AuthenticationActions.h"
#include "desktop/CategoryActions.h"
#include "desktop/DashboardActions.h"
#include "desktop/MessageHandler.h"
#include "desktop/ProductActions.h"
#include "desktop/SupplierActions.h"
#include "desktop/StockMovementActions.h"
#include "desktop/PurchaseOrderActions.h"
#include "desktop/UserManagementActions.h"
#include "desktop/FirearmActions.h"
#include "desktop/CustomerActions.h"

static HWND g_window = nullptr;
static ComPtr<ICoreWebView2Controller> g_controller;
static ComPtr<ICoreWebView2> g_webview;
static MessageHandler g_messageHandler;
static EventRegistrationToken g_messageToken{};
static EventRegistrationToken g_navigationToken{};
static EventRegistrationToken g_newWindowToken{};
static std::filesystem::path g_appDataDirectory;
static std::unique_ptr<ApplicationLogger> g_applicationLogger;

static std::string WideToUtf8(const wchar_t* text)
{
    if (!text)
        return {};

    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1,
                                   nullptr, 0, nullptr, nullptr);
    if (size <= 1)
        return {};

    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1,
                        out.data(), size, nullptr, nullptr);
    out.pop_back();
    return out;
}

static std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty())
        return {};

    int size = MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                   static_cast<int>(text.size()),
                                   nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(),
                        static_cast<int>(text.size()),
                        out.data(), size);
    return out;
}

// The connection is created once and shared. Startup verifies connectivity
// and migration state before showing the application.
static std::unique_ptr<DatabaseConnection> g_database;
static PasswordHasher g_passwordHasher;
static std::unique_ptr<UserRepository> g_userRepository;
static std::unique_ptr<AuthenticationService> g_authenticationService;
static std::unique_ptr<ProductRepository> g_productRepository;
static std::unique_ptr<ProductService> g_productService;
static std::unique_ptr<CategoryRepository> g_categoryRepository;
static std::unique_ptr<CategoryService> g_categoryService;
static std::unique_ptr<AssignmentRepository> g_assignmentRepository;
static std::unique_ptr<AssignmentService> g_assignmentService;
static std::unique_ptr<NotificationRepository> g_notificationRepository;
static std::unique_ptr<NotificationService> g_notificationService;
static std::unique_ptr<DashboardRepository> g_dashboardRepository;
static std::unique_ptr<DashboardService> g_dashboardService;
static std::unique_ptr<SupplierRepository> g_supplierRepository;
static std::unique_ptr<SupplierService> g_supplierService;
static std::unique_ptr<StockMovementRepository> g_stockMovementRepository;
static std::unique_ptr<StockMovementService> g_stockMovementService;
static std::unique_ptr<PurchaseOrderRepository> g_purchaseOrderRepository;
static std::unique_ptr<PurchaseOrderService> g_purchaseOrderService;
static std::unique_ptr<FirearmRepository> g_firearmRepository;
static std::unique_ptr<FirearmService> g_firearmService;
static std::unique_ptr<CustomerRepository> g_customerRepository;
static std::unique_ptr<CustomerService> g_customerService;

static std::unique_ptr<ReportRepository> g_reportRepository;
static std::unique_ptr<ReportService> g_reportService;
static std::unique_ptr<AuditRepository> g_auditRepository;
static std::unique_ptr<AuditService> g_auditService;
static std::unique_ptr<DatabaseHealthRepository> g_healthRepository;
static std::unique_ptr<DatabaseBackupRepository> g_backupRepository;
static std::unique_ptr<SystemAdministrationService> g_systemAdministrationService;
static std::unique_ptr<FileSystemSettingsRepository> g_systemSettingsRepository;
static std::unique_ptr<SystemSettingsService> g_systemSettingsService;

static SystemSettingsService& GetSystemSettingsService()
{
    if (!g_systemSettingsService)
    {
        g_systemSettingsRepository =
            std::make_unique<FileSystemSettingsRepository>(
                g_appDataDirectory / L"settings.txt");
        g_systemSettingsService =
            std::make_unique<SystemSettingsService>(
                *g_systemSettingsRepository);
    }
    return *g_systemSettingsService;
}

// Returns the single shared connection, connecting if needed.
static DatabaseConnection& GetDatabase()
{
    if (!g_database)
        g_database = std::make_unique<DatabaseConnection>(
            DatabaseConfig::fromEnvironment()); // throws if unset

    g_database->connect(); // throws DatabaseError on failure
    return *g_database;
}

static AuthenticationService& GetAuthenticationService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_authenticationService)
    {
        g_userRepository = std::make_unique<UserRepository>(db);
        g_authenticationService = std::make_unique<AuthenticationService>(
            *g_userRepository, g_passwordHasher);
    }
    return *g_authenticationService;
}

static std::unique_ptr<UserManagementService> g_userManagementService;

static UserManagementService& GetUserManagementService()
{
    GetAuthenticationService(); // connects and creates the user repository
    if (!g_userManagementService)
        g_userManagementService = std::make_unique<UserManagementService>(
            *g_userRepository, g_passwordHasher);
    return *g_userManagementService;
}

static ProductService& GetProductService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_productService)
    {
        g_productRepository = std::make_unique<ProductRepository>(db);
        g_productService = std::make_unique<ProductService>(*g_productRepository);
    }
    return *g_productService;
}

static CategoryService& GetCategoryService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_categoryService)
    {
        g_categoryRepository = std::make_unique<CategoryRepository>(db);
        g_categoryService =
            std::make_unique<CategoryService>(*g_categoryRepository);
    }
    return *g_categoryService;
}

static SupplierService& GetSupplierService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_supplierService)
    {
        g_supplierRepository = std::make_unique<SupplierRepository>(db);
        g_supplierService =
            std::make_unique<SupplierService>(*g_supplierRepository);
    }
    return *g_supplierService;
}

static StockMovementService& GetStockMovementService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_stockMovementService)
    {
        g_stockMovementRepository =
            std::make_unique<StockMovementRepository>(db);
        g_stockMovementService = std::make_unique<StockMovementService>(
            *g_stockMovementRepository);
    }
    return *g_stockMovementService;
}

static PurchaseOrderService& GetPurchaseOrderService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_purchaseOrderService)
    {
        g_purchaseOrderRepository =
            std::make_unique<PurchaseOrderRepository>(db);
        g_purchaseOrderService =
            std::make_unique<PurchaseOrderService>(*g_purchaseOrderRepository);
    }
    return *g_purchaseOrderService;
}

static FirearmService& GetFirearmService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_firearmService)
    {
        g_firearmRepository = std::make_unique<FirearmRepository>(db);
        g_firearmService =
            std::make_unique<FirearmService>(*g_firearmRepository);
    }
    return *g_firearmService;
}

static CustomerService& GetCustomerService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_customerService)
    {
        g_customerRepository = std::make_unique<CustomerRepository>(db);
        g_customerService =
            std::make_unique<CustomerService>(*g_customerRepository);
    }
    return *g_customerService;
}

static AssignmentService& GetAssignmentService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_assignmentService)
    {
        g_assignmentRepository = std::make_unique<AssignmentRepository>(db);
        g_assignmentService =
            std::make_unique<AssignmentService>(*g_assignmentRepository);
    }
    return *g_assignmentService;
}

static NotificationService& GetNotificationService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_notificationService)
    {
        g_notificationRepository =
            std::make_unique<NotificationRepository>(db);
        g_notificationService =
            std::make_unique<NotificationService>(*g_notificationRepository);
    }
    return *g_notificationService;
}

static const json::Value* objectValue(const json::Value* value,
                                     const char* key)
{
    return value ? value->find(key) : nullptr;
}

static std::optional<long long> integerValue(const json::Value* value)
{
    if (!value || value->type != json::Value::Type::Number ||
        !std::isfinite(value->number) ||
        value->number != std::floor(value->number) ||
        value->number < 0 ||
        value->number > 9007199254740991.0)
        return std::nullopt;
    return static_cast<long long>(value->number);
}

static std::optional<long long> signedIntegerValue(const json::Value* value)
{
    if (!value || value->type != json::Value::Type::Number ||
        !std::isfinite(value->number) ||
        value->number != std::floor(value->number) ||
        value->number < -9007199254740991.0 ||
        value->number > 9007199254740991.0)
        return std::nullopt;
    return static_cast<long long>(value->number);
}

static bool sameStringArray(const json::Value* left,
                            const json::Value* right)
{
    if (!left || !right ||
        left->type != json::Value::Type::Array ||
        right->type != json::Value::Type::Array ||
        left->array.size() != right->array.size())
        return false;
    for (size_t i = 0; i < left->array.size(); ++i)
        if (!left->array[i].isString() || !right->array[i].isString() ||
            left->array[i].string != right->array[i].string)
            return false;
    return true;
}

static std::string uniqueEventKey(const std::string& prefix,
                                  std::optional<int> actorUserId)
{
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto ticks =
        std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    return prefix + ":" + std::to_string(actorUserId.value_or(0)) + ":" +
           std::to_string(ticks);
}

static void RecordNotifications(const std::string& action,
                                const json::Value& data,
                                const std::string& resultJson,
                                std::optional<int> actorUserId)
{
    if (action != "create_assignment" &&
        action != "complete_assignment" &&
        action != "review_stock_count" &&
        action != "record_stock_movement" &&
        action != "create_product" &&
        action != "update_product" &&
        action != "create_user" &&
        action != "set_role_permissions" &&
        action != "assign_user_role")
        return;

    const auto result = json::parse(resultJson);
    if (!result || !result->isObject())
        throw std::runtime_error(
            "The completed action returned invalid notification data.");

    NotificationService& notifications = GetNotificationService();

    if (action == "create_assignment")
    {
        const auto assignedTo = integerValue(result->find("assignedTo"));
        const auto assignmentId = integerValue(result->find("id"));
        if (!assignedTo || *assignedTo <= 0 ||
            *assignedTo > (std::numeric_limits<int>::max)() ||
            !assignmentId)
            throw std::runtime_error(
                "The created assignment is missing its recipient or id.");
        const std::string product =
            result->getString("productName").value_or("inventory record");
        const std::string assignmentNumber =
            std::to_string(*assignmentId);
        notifications.notifyUser(
            static_cast<int>(*assignedTo),
            "assignment_new:" + assignmentNumber, "assignment_new",
            "New work assignment",
            "Assignment #" + assignmentNumber + " (" + product +
                ") was assigned to you.",
            "assignment", assignmentNumber);
        return;
    }

    if (action == "complete_assignment")
    {
        const json::Value* assignment = result->find("assignment");
        const auto assignmentId =
            integerValue(objectValue(assignment, "id"));
        if (!assignmentId)
            throw std::runtime_error(
                "The completed assignment is missing its id.");
        const std::string id = std::to_string(*assignmentId);
        const std::string product =
            assignment->getString("productName").value_or("inventory record");
        const std::string message =
            "Staff completed assignment #" + id + " (" + product + ").";
        notifications.notifyRole(
            "admin", "assignment_completed:" + id, "assignment_completed",
            "Staff completed an assignment", message, "assignment", id);

        const auto expected =
            integerValue(objectValue(assignment, "expectedQuantity"));
        const auto actual =
            integerValue(objectValue(assignment, "actualQuantity"));
        if (expected && actual)
        {
            const long long variance = *actual - *expected;
            const long long absoluteVariance =
                variance < 0 ? -variance : variance;
            if (absoluteVariance * 100LL > *expected * 10LL)
            {
                notifications.notifyRole(
                    "admin", "assignment_variance:" + id,
                    "significant_stock_variance",
                    "Significant stock variance detected",
                    "Assignment #" + id + " for " + product +
                        " recorded a variance of " +
                        std::to_string(variance) + ".",
                    "assignment", id);
            }
        }

        const auto previous = integerValue(result->find("previousQuantity"));
        const auto current = integerValue(result->find("newQuantity"));
        const auto reorder =
            integerValue(objectValue(assignment, "reorderLevel"));
        if (previous && current && reorder &&
            *previous > *reorder && *current <= *reorder)
        {
            notifications.notifyRole(
                "admin", "low_stock:assignment:" + id, "low_stock",
                "Product reached reorder level",
                product + " reached its reorder level after assignment #" +
                    id + ".",
                "product",
                std::to_string(integerValue(
                    objectValue(assignment, "productId")).value_or(0)));
        }
        return;
    }

    if (action == "review_stock_count")
    {
        const auto assignmentId = integerValue(result->find("id"));
        const auto current = integerValue(result->find("currentQuantity"));
        const auto reorder = integerValue(result->find("reorderLevel"));
        const auto change =
            signedIntegerValue(result->find("movementQuantityChange"));
        if (assignmentId && current && reorder && change &&
            result->getString("approvalStatus").value_or("") == "APPROVED" &&
            static_cast<long long>(*current) - *change > *reorder &&
            *current <= *reorder)
        {
            const std::string id = std::to_string(*assignmentId);
            notifications.notifyRole(
                "admin", "low_stock:approval:" + id, "low_stock",
                "Product reached reorder level",
                result->getString("productName")
                    .value_or("A product") +
                    " reached its reorder level after count approval.",
                "product",
                std::to_string(integerValue(result->find("productId"))
                                   .value_or(0)));
        }
        return;
    }

    if (action == "record_stock_movement")
    {
        const auto productId = integerValue(result->find("productId"));
        const auto movementId = integerValue(result->find("id"));
        const auto change = signedIntegerValue(result->find("quantityChange"));
        if (!productId ||
            *productId > (std::numeric_limits<int>::max)() ||
            !movementId || !change)
            throw std::runtime_error(
                "The stock movement is missing its product or quantity.");
        const Product product =
            GetProductService().getProduct(static_cast<int>(*productId));
        const long long previous =
            static_cast<long long>(product.quantity) - *change;
        if (product.active && previous > product.reorderLevel &&
            product.quantity <= product.reorderLevel)
        {
            notifications.notifyRole(
                "admin", "low_stock:movement:" +
                             std::to_string(*movementId),
                "low_stock", "Product reached reorder level",
                product.name + " (" + product.sku +
                    ") reached its reorder level.",
                "product", std::to_string(*productId));
        }
        return;
    }

    if (action == "create_product")
    {
        const auto productId = integerValue(result->find("id"));
        const auto quantity = integerValue(result->find("quantity"));
        const auto reorder = integerValue(result->find("reorderLevel"));
        if (productId && quantity && reorder && *quantity <= *reorder)
        {
            const std::string id = std::to_string(*productId);
            notifications.notifyRole(
                "admin", "low_stock:created_product:" + id, "low_stock",
                "Product reached reorder level",
                result->getString("name").value_or("A new product") +
                    " was created at or below its reorder level.",
                "product", id);
        }
        return;
    }

    if (action == "update_product")
    {
        const auto productId = integerValue(result->find("id"));
        const auto quantity = integerValue(result->find("quantity"));
        const auto reorder = integerValue(result->find("reorderLevel"));
        const auto previousReorder =
            integerValue(result->find("previousReorderLevel"));
        const json::Value* active = result->find("active");
        if (productId && quantity && reorder && previousReorder &&
        active && active->type == json::Value::Type::Bool &&
        active->boolean && *quantity > *previousReorder &&
        *quantity <= *reorder)
        {
            const std::string id = std::to_string(*productId);
            notifications.notifyRole(
                "admin",
                uniqueEventKey("low_stock:reorder_level:" + id, actorUserId),
                "low_stock", "Product reached reorder level",
                result->getString("name").value_or("A product") +
                    " now meets or falls below its reorder level.",
                "product", id);
        }
        return;
    }

    if (action == "create_user")
    {
        const auto userId = integerValue(result->find("id"));
        if (!userId)
            throw std::runtime_error("The created account is missing its id.");
        const std::string id = std::to_string(*userId);
        notifications.notifyRole(
            "super_admin", "user_created:" + id, "user_created",
            "New user account created",
            result->getString("fullName").value_or("A user") +
                " (" + result->getString("username").value_or("") +
                ") was added as " +
                result->getString("role").value_or("a user") + ".",
            "user", id);
        return;
    }

    if (action == "set_role_permissions")
    {
        if (sameStringArray(result->find("previousPermissions"),
                            result->find("newPermissions")))
            return;
        const std::string role =
            result->getString("role").value_or("a role");
        notifications.notifyRole(
            "super_admin",
            uniqueEventKey("permissions_changed:" + role, actorUserId),
            "permissions_changed", "Permission configuration changed",
            "Permissions for the " + role + " role were updated.",
            "role", role);
        return;
    }

    if (action == "assign_user_role")
    {
        const std::string previousRole =
            result->getString("previousRole").value_or("");
        const std::string role = result->getString("role").value_or("");
        if (previousRole != role)
        {
            notifications.notifyRole(
                "super_admin",
                uniqueEventKey(
                    "user_role_changed:" +
                        result->getString("id").value_or("unknown"),
                    actorUserId),
                "permissions_changed", "Permission configuration changed",
                "A user account's role was changed from " + previousRole +
                    " to " + role + ".",
                "user", result->getString("id").value_or(""));
        }
    }
}

static DashboardService& GetDashboardService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_dashboardService)
    {
        g_dashboardRepository = std::make_unique<DashboardRepository>(db);
        g_dashboardService =
            std::make_unique<DashboardService>(*g_dashboardRepository);
    }
    return *g_dashboardService;
}

static ReportService& GetReportService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_reportService)
    {
        g_reportRepository = std::make_unique<ReportRepository>(db);
        g_reportService =
            std::make_unique<ReportService>(*g_reportRepository);
    }
    return *g_reportService;
}

static AuditService& GetAuditService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_auditService)
    {
        g_auditRepository = std::make_unique<AuditRepository>(db);
        g_auditService =
            std::make_unique<AuditService>(*g_auditRepository);
    }
    return *g_auditService;
}

static SystemAdministrationService& GetSystemAdministrationService()
{
    DatabaseConnection& db = GetDatabase();
    if (!g_systemAdministrationService)
    {
        g_healthRepository =
            std::make_unique<DatabaseHealthRepository>(db);
        g_backupRepository = std::make_unique<DatabaseBackupRepository>(
            DatabaseConfig::fromEnvironment());
        g_systemAdministrationService =
            std::make_unique<SystemAdministrationService>(
                *g_healthRepository, *g_backupRepository);
    }
    return *g_systemAdministrationService;
}

static void RegisterMessageHandler()
{
    registerActions(g_messageHandler);
    registerAuthenticationActions(
        g_messageHandler, GetAuthenticationService);
    installAuthorization(g_messageHandler, GetAuthenticationService);
    g_messageHandler.setAuditActorResolver(
        [](const json::Value& data) -> std::optional<int>
        {
            const json::Value* token = data.find("sessionToken");
            if (!token || !token->isString())
                return std::nullopt;
            const auto user =
                GetAuthenticationService().currentSession(token->string);
            return user ? std::optional<int>(user->id) : std::nullopt;
        });
    g_messageHandler.setAuditHandler(
        [](const std::string& action, const json::Value& data,
           const std::string& resultJson, std::optional<int> actorUserId)
        {
            if (!actorUserId && action == "login")
            {
                const auto result = json::parse(resultJson);
                const json::Value* token =
                    result ? result->find("sessionToken") : nullptr;
                if (token && token->isString())
                {
                    const auto user = GetAuthenticationService().currentSession(
                        token->string);
                    if (user)
                        actorUserId = user->id;
                }
            }
            if (actorUserId && *actorUserId > 0)
                GetAuditService().recordAction(
                    *actorUserId, action, data, resultJson);
        });
    g_messageHandler.setPostActionHandler(
        [](const std::string& action, const json::Value& data,
           const std::string& resultJson,
           std::optional<int> actorUserId)
        {
            RecordNotifications(action, data, resultJson, actorUserId);
        });
    g_messageHandler.setDiagnosticHandler(
        [](const std::string& event)
        {
            if (g_applicationLogger)
                g_applicationLogger->write(event);
        });
    registerUserManagementActions(
        g_messageHandler, GetUserManagementService, GetAuthenticationService);
    registerNotificationActions(
        g_messageHandler, GetNotificationService, GetAuthenticationService);
    registerProductActions(g_messageHandler, GetProductService);
    registerCategoryActions(g_messageHandler, GetCategoryService);
    registerSupplierActions(g_messageHandler, GetSupplierService);
    registerStockMovementActions(
        g_messageHandler, GetStockMovementService, GetProductService,
        [](const std::string& token)
        {
            return GetAuthenticationService().requireCurrentUser(token);
        });
    registerPurchaseOrderActions(
        g_messageHandler, GetPurchaseOrderService,
        [](const std::string& token)
        {
            return GetAuthenticationService().requireCurrentUser(token);
        },
        GetProductService);
    registerFirearmActions(
        g_messageHandler, GetFirearmService,
        [](const std::string& token)
        {
            return GetAuthenticationService().requireCurrentUser(token);
        });
    registerCustomerActions(
        g_messageHandler, GetCustomerService,
        [](const std::string& token)
        {
            return GetAuthenticationService().requireCurrentUser(token);
        });
    registerDashboardActions(g_messageHandler, GetDashboardService);
    registerAssignmentActions(
        g_messageHandler, GetAssignmentService, GetAuthenticationService);
    registerReportActions(g_messageHandler, GetReportService);
    registerAuditActions(g_messageHandler, GetAuditService,
                         GetAuthenticationService);
    registerSystemAdministrationActions(
        g_messageHandler, GetSystemAdministrationService,
        []
        {
            if (!g_applicationLogger)
                throw std::runtime_error("Application logger is unavailable.");
            return g_applicationLogger->recentErrors(20);
        });
    registerSystemSettingsActions(
        g_messageHandler, GetSystemSettingsService);
    registerActionAliases(g_messageHandler);

    // Keep the page on trusted application content only.
    g_webview->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*,
               ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT
            {
                LPWSTR uri = nullptr;
                if (FAILED(args->get_Uri(&uri)) || !uri)
                {
                    args->put_Cancel(TRUE);
                    return S_OK;
                }
                const std::wstring target(uri);
                CoTaskMemFree(uri);
                if (target.rfind(L"https://app.local/", 0) != 0)
                    args->put_Cancel(TRUE);
                return S_OK;
            }).Get(),
        &g_navigationToken);

    // No pop-up windows: external links are blocked, not opened.
    g_webview->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*,
               ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT
            {
                args->put_Handled(TRUE);
                return S_OK;
            }).Get(),
        &g_newWindowToken);

    ComPtr<ICoreWebView2Settings> settings;
    if (SUCCEEDED(g_webview->get_Settings(&settings)) && settings)
    {
        settings->put_AreHostObjectsAllowed(FALSE);
        settings->put_IsWebMessageEnabled(TRUE);
#ifdef NDEBUG
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
#endif
    }

    g_webview->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [](ICoreWebView2*,
               ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT
            {
                // Only accept messages from our own frontend origin.
                LPWSTR source = nullptr;
                if (FAILED(args->get_Source(&source)) || !source)
                    return S_OK;

                std::wstring origin(source);
                CoTaskMemFree(source);

                if (origin.rfind(L"https://app.local/", 0) != 0)
                    return S_OK;

                // Messages are sent as JSON strings by bridge.js.
                LPWSTR raw = nullptr;
                std::string response;

                if (SUCCEEDED(args->TryGetWebMessageAsString(&raw)) && raw)
                {
                    const size_t rawLength = wcslen(raw);
                    std::string request = WideToUtf8(raw);
                    response = g_messageHandler.handle(request);
                    SecureZeroMemory(request.data(), request.size());
                    SecureZeroMemory(raw, rawLength * sizeof(wchar_t));
                    CoTaskMemFree(raw);
                }
                else
                {
                    response = "{\"id\":\"\",\"ok\":false,"
                               "\"error\":\"Message must be a JSON string.\"}";
                }

                g_webview->PostWebMessageAsJson(
                    Utf8ToWide(response).c_str());

                return S_OK;
            }).Get(),
        &g_messageToken);
}

static std::wstring GetFrontendDirectory()
{
    wchar_t path[MAX_PATH]{};

    if (GetModuleFileNameW(nullptr, path, MAX_PATH) == 0)
        return {};

    std::filesystem::path exePath(path);

    return (exePath.parent_path() / L"frontend").wstring();
}

static void ResizeWebView()
{
    if (!g_controller || !g_window)
        return;

    RECT bounds{};

    GetClientRect(g_window, &bounds);

    g_controller->put_Bounds(bounds);
}

static LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    switch (message)
    {
        case WM_SIZE:
        {
            ResizeWebView();
            return 0;
        }

        case WM_DESTROY:
        {
            if (g_webview && g_messageToken.value != 0)
                g_webview->remove_WebMessageReceived(g_messageToken);
            if (g_webview && g_navigationToken.value != 0)
                g_webview->remove_NavigationStarting(g_navigationToken);
            if (g_webview && g_newWindowToken.value != 0)
                g_webview->remove_NewWindowRequested(g_newWindowToken);
            if (g_controller)
                g_controller->Close();
            PostQuitMessage(0);
            return 0;
        }
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

// Shows an error dialog and closes the app (initialization cannot continue).
static void FailStartup(HWND hwnd, const wchar_t* message, HRESULT hr)
{
    wchar_t code[16]{};
    swprintf_s(code, L"0x%08X", static_cast<unsigned>(hr));

    std::wstring text = message;
    text += L"\n\nError code: ";
    text += code;

    MessageBoxW(hwnd, text.c_str(), L"WebView2 Error", MB_OK | MB_ICONERROR);

    if (hwnd && IsWindow(hwnd))
        DestroyWindow(hwnd);
}

// Called when the WebView2 controller is ready: configure it and navigate.
static HRESULT OnControllerCreated(HWND hwnd, ICoreWebView2Controller* controller)
{
    g_controller = controller;

    HRESULT hr = controller->get_CoreWebView2(&g_webview);
    if (FAILED(hr) || !g_webview)
    {
        FailStartup(hwnd, L"Failed to get the WebView2 browser interface.", hr);
        return hr;
    }

    ResizeWebView();

    ComPtr<ICoreWebView2_3> webview3;
    hr = g_webview.As(&webview3);
    if (FAILED(hr))
    {
        FailStartup(hwnd,
                    L"The installed WebView2 Runtime is too old. "
                    L"Please update it.",
                    hr);
        return hr;
    }

    const std::wstring frontendDir = GetFrontendDirectory();
    if (!std::filesystem::exists(std::filesystem::path(frontendDir) / L"index.html"))
    {
        FailStartup(hwnd,
                    (L"Frontend files not found in:\n" + frontendDir).c_str(),
                    HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND));
        return HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
    }

    hr = webview3->SetVirtualHostNameToFolderMapping(
        L"app.local",
        frontendDir.c_str(),
        COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
    if (FAILED(hr))
    {
        FailStartup(hwnd, L"Failed to configure the frontend directory.", hr);
        return hr;
    }

    // Register the message handler only after the page is configured.
    RegisterMessageHandler();

    hr = g_webview->Navigate(L"https://app.local/index.html");
    if (FAILED(hr))
    {
        FailStartup(hwnd, L"Failed to load the application page.", hr);
        return hr;
    }

    return S_OK;
}

static HRESULT InitializeWebView(HWND hwnd)
{
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        nullptr,
        nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT result,
                   ICoreWebView2Environment* environment) -> HRESULT
            {
                if (FAILED(result) || !environment)
                {
                    FailStartup(hwnd,
                                L"Failed to create the WebView2 environment.",
                                FAILED(result) ? result : E_POINTER);
                    return result;
                }

                HRESULT hr2 = environment->CreateCoreWebView2Controller(
                    hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hwnd](HRESULT result,
                               ICoreWebView2Controller* controller) -> HRESULT
                        {
                            if (FAILED(result) || !controller)
                            {
                                FailStartup(hwnd,
                                            L"Failed to create the WebView2 controller.",
                                            FAILED(result) ? result : E_POINTER);
                                return result;
                            }

                            return OnControllerCreated(hwnd, controller);
                        }).Get());

                if (FAILED(hr2))
                    FailStartup(hwnd, L"Failed to start the WebView2 controller.", hr2);

                return hr2;
            }).Get());

    if (FAILED(hr))
    {
        FailStartup(hwnd,
                    L"The Microsoft Edge WebView2 Runtime is not available.\n"
                    L"Install it from https://go.microsoft.com/fwlink/p/?LinkId=2124703",
                    hr);
    }

    return hr;
}

int WINAPI wWinMain(
    HINSTANCE hInstance,
    HINSTANCE,
    PWSTR,
    int nCmdShow)
{
    wchar_t localAppData[MAX_PATH]{};
    const DWORD appDataLength = GetEnvironmentVariableW(
        L"LOCALAPPDATA", localAppData, static_cast<DWORD>(
            sizeof(localAppData) / sizeof(localAppData[0])));
    if (appDataLength == 0 ||
        appDataLength >= sizeof(localAppData) / sizeof(localAppData[0]))
    {
        MessageBoxW(nullptr, L"Could not locate the Windows Local AppData folder.",
                    L"Startup Error", MB_OK | MB_ICONERROR);
        return 1;
    }
    g_appDataDirectory =
        std::filesystem::path(localAppData) / L"Company Inventory System";
    g_applicationLogger = std::make_unique<ApplicationLogger>(
        g_appDataDirectory / L"Logs" / L"application.log");
    g_applicationLogger->write("application_started");

    try
    {
        GetDatabase();
    }
    catch (const std::exception& ex)
    {
        const std::wstring message = Utf8ToWide(ex.what());
        MessageBoxW(nullptr, message.c_str(), L"Database Startup Error",
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    // WebView2 requires a single-threaded apartment on the UI thread.
    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(comHr))
    {
        MessageBoxW(nullptr, L"Failed to initialize COM.",
                    L"Startup Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    const wchar_t CLASS_NAME[] = L"CompanyInventoryWebViewWindow";

    WNDCLASSW wc{};

    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);

    if (!RegisterClassW(&wc))
    {
        MessageBoxW(nullptr, L"Failed to register the window class.",
                    L"Startup Error", MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    g_window = CreateWindowExW(
        0,
        CLASS_NAME,
        L"Company Inventory System",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        1200,
        800,
        nullptr,
        nullptr,
        hInstance,
        nullptr
    );

    if (!g_window)
    {
        MessageBoxW(nullptr, L"Failed to create the main window.",
                    L"Startup Error", MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    ShowWindow(g_window, nCmdShow);

    // On immediate failure InitializeWebView has already shown an error and
    // destroyed the window, so the message loop below exits right away.
    InitializeWebView(g_window);

    MSG message{};

    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    // COM objects must be released before CoUninitialize.
    g_controller.Reset();
    g_webview.Reset();
    g_auditService.reset();
    g_auditRepository.reset();
    g_systemSettingsService.reset();
    g_systemSettingsRepository.reset();
    g_systemAdministrationService.reset();
    g_backupRepository.reset();
    g_healthRepository.reset();
    g_reportService.reset();
    g_reportRepository.reset();
    g_dashboardService.reset();
    g_dashboardRepository.reset();
    g_assignmentService.reset();
    g_assignmentRepository.reset();
    g_userManagementService.reset();
    g_authenticationService.reset();
    g_userRepository.reset();
    g_supplierService.reset();
    g_supplierRepository.reset();
    g_stockMovementService.reset();
    g_stockMovementRepository.reset();
    g_firearmService.reset();
    g_firearmRepository.reset();
    g_categoryService.reset();
    g_categoryRepository.reset();
    g_productService.reset();
    g_productRepository.reset();
    g_database.reset();
    g_applicationLogger.reset();
    CoUninitialize();

    return static_cast<int>(message.wParam);
}
