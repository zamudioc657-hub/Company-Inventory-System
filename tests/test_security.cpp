// Requests sent straight to the native message handler, as a modified or
// hostile frontend could send them.
#include <doctest/doctest.h>

#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "FakeAuthRepository.h"
#include "FakeUserManagementRepository.h"
#include "desktop/Actions.h"
#include "desktop/AssignmentActions.h"
#include "desktop/AuditActions.h"
#include "desktop/AuthenticationActions.h"
#include "desktop/FirearmActions.h"
#include "desktop/CategoryActions.h"
#include "desktop/CustomerActions.h"
#include "desktop/DashboardActions.h"
#include "desktop/NotificationActions.h"
#include "desktop/ProductActions.h"
#include "desktop/PurchaseOrderActions.h"
#include "desktop/ReportActions.h"
#include "desktop/StockMovementActions.h"
#include "desktop/SupplierActions.h"
#include "desktop/SystemAdministrationActions.h"
#include "desktop/SystemSettingsActions.h"
#include "desktop/UserManagementActions.h"

namespace
{
    const std::string kPassword = "correct horse battery staple";
    const std::set<std::string> kPublicActions{
        "login", "get_current_session", "logout", "get_app_info"};
    // Any signed-in user may call these; they only see their own inbox.
    const std::set<std::string> kSessionOnlyActions{
        "get_notifications", "get_notification_count",
        "mark_notification_read", "mark_all_notifications_read"};

    // Every production action, wired with the production authorization check.
    // All services except authentication and user management are traps that
    // count the calls that got past authorization.
    struct Application
    {
        FakeAuthRepository authRepository;
        FakePasswordHasher hasher;
        AuthenticationService authentication{authRepository, hasher};
        FakeUsers users;
        UserManagementService userManagement{users, hasher};
        MessageHandler handler;
        int reached = 0;

        template <class Service>
        auto trap()
        {
            return [this]() -> Service&
            {
                ++reached;
                throw std::runtime_error("Service reached.");
            };
        }

        Application()
        {
            const auto auth = [this]() -> AuthenticationService&
            { return authentication; };
            registerActions(handler);
            registerAuthenticationActions(handler, auth);
            installAuthorization(handler, auth);
            registerUserManagementActions(
                handler,
                [this]() -> UserManagementService& { return userManagement; },
                auth);
            registerNotificationActions(
                handler, trap<NotificationService>(), auth);
            registerProductActions(handler, trap<ProductService>());
            registerFirearmActions(
                handler, trap<FirearmService>(),
                [this](const std::string& token)
                { return authentication.requireCurrentUser(token); });
            registerCustomerActions(
                handler, trap<CustomerService>(),
                [this](const std::string& token)
                { return authentication.requireCurrentUser(token); });
            registerCategoryActions(handler, trap<CategoryService>());
            registerSupplierActions(handler, trap<SupplierService>());
            registerStockMovementActions(handler,
                                         trap<StockMovementService>(),
                                         trap<ProductService>());
            registerPurchaseOrderActions(
                handler, trap<PurchaseOrderService>(),
                [this](const std::string& token)
                { return authentication.requireCurrentUser(token); });
            registerDashboardActions(handler, trap<DashboardService>());
            registerAssignmentActions(handler, trap<AssignmentService>(),
                                      auth);
            registerReportActions(handler, trap<ReportService>());
            registerAuditActions(handler, trap<AuditService>(), auth);
            registerSystemAdministrationActions(
                handler, trap<SystemAdministrationService>(),
                [this]() -> std::vector<std::string>
                {
                    ++reached;
                    return {};
                });
            registerSystemSettingsActions(handler,
                                          trap<SystemSettingsService>());
            registerActionAliases(handler);
        }

        std::string signIn(int id, const std::string& username,
                           const std::string& role,
                           std::vector<std::string> permissions)
        {
            UserCredential credential;
            credential.user.id = id;
            credential.user.username = username;
            credential.user.role = role;
            credential.user.permissions = std::move(permissions);
            credential.passwordHash = "fake-hash:" + kPassword;
            authRepository.users[username] = credential;
            return authentication.login(username, kPassword).sessionToken;
        }

        std::string call(const std::string& action, const std::string& data)
        {
            return handler.handle("{\"id\":\"1\",\"action\":" +
                                  json::quote(action) + ",\"data\":{" + data +
                                  "}}");
        }
    };

    std::string session(const std::string& token)
    {
        return "\"sessionToken\":" + json::quote(token);
    }

    bool contains(const std::string& text, const std::string& part)
    {
        return text.find(part) != std::string::npos;
    }

    bool succeeded(const std::string& response)
    {
        return contains(response, "\"ok\":true");
    }

    // The canonical actions that must never run without a session.
    std::vector<std::string> protectedNames(const MessageHandler& handler)
    {
        std::vector<std::string> names;
        for (const std::string& name : handler.actionNames())
            if (!kPublicActions.count(name))
                names.push_back(name);
        return names;
    }
}

TEST_CASE("every registered action has an explicit permission rule")
{
    Application app;
    for (const std::string& name : app.handler.actionNames())
    {
        // Aliases contain a '.'; they are authorized under their target.
        // test_message is a development echo that is denied to everyone.
        if (name.find('.') != std::string::npos ||
            kPublicActions.count(name) || name == "test_message")
            continue;
        INFO(name);
        const std::string permission =
            AuthenticationService::requiredPermission(name);
        CHECK(permission != "unmapped.action");
        CHECK(permission.empty() == (kSessionOnlyActions.count(name) == 1));
    }
}

TEST_CASE("direct requests without a valid session never reach a service")
{
    Application app;
    const std::string loggedOut =
        app.signIn(1, "root", "super_admin", {"products.view"});
    app.authentication.logout(loggedOut);

    const std::vector<std::string> attempts{
        "",
        "\"sessionToken\":\"\"",
        "\"sessionToken\":\"session-999\"",
        "\"sessionToken\":12345",
        "\"sessionToken\":null",
        session(loggedOut),
        "\"userId\":1,\"role\":\"super_admin\","
        "\"permissions\":[\"roles.manage\"]"};

    const std::vector<std::string> names = protectedNames(app.handler);
    REQUIRE(names.size() > 60);
    for (const std::string& name : names)
        for (const std::string& data : attempts)
        {
            INFO(name << " {" << data << "}");
            const std::string response = app.call(name, data);
            CHECK_FALSE(succeeded(response));
            CHECK(contains(response, "Authentication required."));
        }
    CHECK(app.reached == 0);
    CHECK(app.users.accounts.size() == 3);
}

TEST_CASE("a session without permissions is refused by every protected action")
{
    Application app;
    const std::string token = app.signIn(9, "nobody", "staff", {});

    for (const std::string& name : protectedNames(app.handler))
    {
        if (kSessionOnlyActions.count(name))
            continue;
        INFO(name);
        const std::string response = app.call(
            name, session(token) +
                      ",\"role\":\"super_admin\",\"actorRole\":\"super_admin\"");
        CHECK(contains(response,
                       "You are not authorized to perform this action."));
    }
    CHECK(app.reached == 0);
}

TEST_CASE("staff and admins cannot escalate their own privileges")
{
    Application app;
    const std::string staff = app.signIn(
        3, "worker", "staff", {"staff.dashboard.view", "products.view"});
    const std::string admin = app.signIn(
        2, "boss", "admin", {"dashboard.view", "users.manage"});
    const std::string newAccount =
        ",\"username\":\"evil\",\"fullName\":\"E\",\"password\":" +
        json::quote(kPassword);
    const std::string grantAll =
        ",\"role\":\"staff\",\"permissions\":[\"roles.manage\"]";

    const auto refused = [&](const std::string& token,
                             const std::string& action,
                             const std::string& data)
    {
        INFO(action << " " << data);
        CHECK_FALSE(succeeded(app.call(action, session(token) + data)));
    };

    refused(staff, "assign_user_role", ",\"id\":3,\"role\":\"super_admin\"");
    refused(staff, "set_role_permissions", grantAll);
    refused(staff, "roles.permissions.update", grantAll);
    refused(staff, "create_user", newAccount + ",\"role\":\"staff\"");
    refused(staff, "users.create", newAccount + ",\"role\":\"super_admin\"");
    refused(staff, "activate_user", ",\"id\":2");

    refused(admin, "assign_user_role", ",\"id\":2,\"role\":\"super_admin\"");
    refused(admin, "set_role_permissions", grantAll);
    refused(admin, "create_user", newAccount + ",\"role\":\"admin\"");
    refused(admin, "users.create", newAccount + ",\"role\":\"super_admin\"");
    refused(admin, "update_user", ",\"id\":1,\"fullName\":\"Taken over\"");
    refused(admin, "deactivate_user", ",\"id\":1");
    app.users.accounts.at(0).active = false;
    refused(admin, "activate_user", ",\"id\":1");

    CHECK(app.users.accounts.size() == 3);
    CHECK(app.users.accounts.at(0).fullName == "Root");
    CHECK_FALSE(app.users.accounts.at(0).active);
    CHECK(app.users.accounts.at(1).role == "admin");
    CHECK(app.users.accounts.at(2).role == "staff");
    CHECK(app.users.savedRole.empty());
}

TEST_CASE("even a Super Admin cannot hand reserved permissions to a role")
{
    Application app;
    const std::string root = app.signIn(
        1, "root", "super_admin", {"users.manage", "roles.manage"});

    for (const char* role : {"admin", "staff"})
        for (const char* reserved :
             {"roles.manage", "backup.manage", "backup.restore",
              "system.health.view"})
        {
            INFO(role << " " << reserved);
            CHECK_FALSE(succeeded(app.call(
                "set_role_permissions",
                session(root) + ",\"role\":\"" + role +
                    "\",\"permissions\":[\"dashboard.view\","
                    "\"users.manage\",\"" + reserved + "\"]")));
        }
    CHECK_FALSE(succeeded(app.call(
        "set_role_permissions",
        session(root) +
            ",\"role\":\"staff\",\"permissions\":[\"dashboard.view\","
            "\"users.manage\",\"firearms.manage\"]")));
    CHECK_FALSE(succeeded(app.call(
        "set_role_permissions",
        session(root) +
            ",\"role\":\"staff\",\"permissions\":[\"dashboard.view\","
            "\"users.manage\",\"firearms.clear_service\"]")));
    CHECK(app.users.savedRole.empty());
}

TEST_CASE("clearing a firearm for service needs its own permission")
{
    Application app;
    const std::string manager =
        app.signIn(2, "armory-admin", "admin", {"firearms.manage"});
    const std::string response =
        app.call("clear_firearm_service", session(manager) + ",\"id\":1");
    CHECK(contains(response,
                   "You are not authorized to perform this action."));
    CHECK(app.reached == 0);
}

TEST_CASE("Staff cannot access firearm actions even with a forged grant")
{
    Application app;
    const std::string staff =
        app.signIn(7, "staff-user", "staff", {"firearms.manage"});
    for (const char* action :
         {"list_firearms", "get_firearm", "create_firearm",
          "update_firearm", "record_firearm_custody",
          "record_firearm_status", "record_firearm_inspection",
          "record_firearm_maintenance", "transfer_firearm", "dispose_firearm",
          "issue_firearm", "return_firearm", "clear_firearm_service"})
    {
        INFO(action);
        const std::string response =
            app.call(action, session(staff) + ",\"id\":1");
        CHECK(contains(response,
                       "You are not authorized to perform this action."));
    }
    CHECK(app.reached == 0);
}

TEST_CASE("Staff cannot access customer records even with a forged grant")
{
    Application app;
    const std::string staff =
        app.signIn(7, "staff-user", "staff", {"customers.manage"});
    for (const char* action :
         {"search_customers", "get_customer", "create_customer",
          "update_customer_verification", "update_customer_membership",
          "get_customer_transactions", "create_customer_transaction",
          "update_customer_transaction_status", "get_customer_payments",
          "update_customer_payment_status", "record_customer_payment"})
    {
        INFO(action);
        const std::string response =
            app.call(action, session(staff) + ",\"customerId\":1");
        CHECK(contains(response,
                       "You are not authorized to perform this action."));
    }
    CHECK(app.reached == 0);
}

TEST_CASE("permission changes apply to requests from an open session")
{
    Application app;
    const std::string token = app.signIn(
        2, "boss", "admin", {"users.manage"});
    User& live = app.authRepository.users.at("boss").user;

    CHECK(succeeded(app.call("get_users", session(token))));

    live.permissions.clear();
    CHECK(contains(app.call("get_users", session(token)),
                   "You are not authorized to perform this action."));
    CHECK(contains(app.call("users.list", session(token)),
                   "You are not authorized to perform this action."));

    live.role = "staff";
    live.permissions = {"products.view"};
    const std::string current =
        app.call("get_current_session", session(token));
    CHECK(contains(current, "\"role\":\"staff\""));
    CHECK_FALSE(contains(current, "users.manage"));

    live.permissions = {"users.manage"};
    CHECK(succeeded(app.call("get_users", session(token))));

    // Deactivated accounts are no longer returned by the repository.
    app.authRepository.users.erase("boss");
    for (const char* action :
         {"get_users", "get_current_session", "get_notifications"})
    {
        INFO(action);
        CHECK(contains(app.call(action, session(token)),
                       "Authentication required."));
    }
}

TEST_CASE("changing a password ends the user's other open sessions")
{
    Application app;
    const std::string first = app.signIn(
        2, "boss", "admin", {"users.manage", "account.password.change"});
    const std::string second =
        app.authentication.login("boss", kPassword).sessionToken;

    CHECK(succeeded(app.call(
        "change_my_password",
        session(first) + ",\"currentPassword\":" + json::quote(kPassword) +
            ",\"newPassword\":\"another long password\"")));
    CHECK(contains(app.call("get_users", session(second)),
                   "Authentication required."));
}
