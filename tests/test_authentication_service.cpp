#include <doctest/doctest.h>

#include "FakeAuthRepository.h"
#include "application/AuthenticationService.h"
#include "application/ServiceErrors.h"

namespace
{
    UserCredential adminCredential()
    {
        UserCredential credential;
        credential.user.id = 1;
        credential.user.username = "admin";
        credential.user.fullName = "Inventory Admin";
        credential.user.role = "super_admin";
        credential.user.permissions = {
            "dashboard.view", "products.view", "products.create",
            "products.edit", "products.deactivate", "categories.view",
            "categories.create", "categories.edit",
            "categories.deactivate", "suppliers.view", "suppliers.create",
            "suppliers.edit", "suppliers.deactivate", "inventory.view",
            "inventory.manage", "users.manage", "audit.view",
            "system.health.view", "backup.manage", "backup.restore"};
        credential.user.permissions.push_back("account.profile.manage");
        credential.user.permissions.push_back("account.password.change");
        credential.passwordHash = "fake-hash:correct horse battery staple";
        return credential;
    }
}

TEST_CASE("login creates a safe session and logout invalidates it")
{
    FakeAuthRepository repository;
    repository.users.emplace("admin", adminCredential());
    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);

    const LoginResult login =
        service.login(" admin ", "correct horse battery staple");
    CHECK(login.sessionToken == "session-1");
    CHECK(login.user.fullName == "Inventory Admin");
    CHECK(login.user.role == "super_admin");
    CHECK(service.currentSession(login.sessionToken)->id == 1);
    CHECK_NOTHROW(service.authorize(login.sessionToken, "create_product"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "activate_product"));
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "deactivate_product"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "get_audit_logs"));
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "get_system_health"));
    CHECK_NOTHROW(service.authorize(
        login.sessionToken, "get_recent_application_errors"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "list_backups"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "create_backup"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "restore_backup"));

    service.logout(login.sessionToken);
    CHECK_FALSE(service.currentSession(login.sessionToken));
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "get_products"),
        "Authentication required.", ValidationError);
}

TEST_CASE("invalid credentials are generic and rate limited")
{
    FakeAuthRepository repository;
    repository.users.emplace("admin", adminCredential());
    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);

    for (int attempt = 0; attempt < 5; ++attempt)
        CHECK_THROWS_WITH_AS(
            service.login("admin", "wrong password"),
            "Invalid username or password.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.login("missing", "wrong password"),
        "Invalid username or password.", ValidationError);
    CHECK(passwordHasher.verifies == 6);
}

TEST_CASE("permission checks deny unassigned and unmapped actions")
{
    FakeAuthRepository repository;
    UserCredential operatorCredential = adminCredential();
    operatorCredential.user.username = "operator";
    operatorCredential.user.role = "staff";
    operatorCredential.user.permissions = {
        "dashboard.view", "products.view", "inventory.view",
        "inventory.manage", "system.config.view"};
    repository.users.emplace("operator", operatorCredential);
    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);
    const LoginResult login =
        service.login("operator", "correct horse battery staple");

    CHECK_NOTHROW(service.authorize(login.sessionToken, "get_dashboard"));
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "get_transactions"));
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "get_stock_batches"));
    CHECK_THROWS_AS(service.authorize(login.sessionToken, "get_report"),
                    ValidationError);
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "get_report_options"),
        ValidationError);
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "record_stock_movement"));
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "get_system_settings"));
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "create_product"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "activate_product"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "deactivate_product"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "get_audit_logs"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "get_system_health"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "get_recent_application_errors"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "create_backup"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "update_system_settings"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "restore_backup"),
        "You are not authorized to perform this action.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "future_unmapped_action"),
        "You are not authorized to perform this action.", ValidationError);
}

TEST_CASE("permission changes take effect in existing sessions")
{
    FakeAuthRepository repository;
    UserCredential credential = adminCredential();
    credential.user.role = "staff";
    credential.user.permissions = {"products.view"};
    repository.users.emplace("admin", credential);

    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);
    const LoginResult login =
        service.login("admin", "correct horse battery staple");
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "create_product"),
        ValidationError);

    repository.users.at("admin").user.permissions.push_back("products.create");
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "create_product"));

    repository.users.at("admin").user.permissions.clear();
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "create_product"),
        ValidationError);

    repository.users.erase("admin");
    CHECK_THROWS_WITH_AS(
        service.authorize(login.sessionToken, "get_products"),
        "Authentication required.", ValidationError);
}

TEST_CASE("admin business permissions do not grant system administration")
{
    FakeAuthRepository repository;
    UserCredential credential = adminCredential();
    credential.user.username = "business-admin";
    credential.user.role = "admin";
    credential.user.permissions = {
        "dashboard.view", "products.view", "products.create",
        "products.edit", "products.deactivate", "categories.view",
        "categories.create", "categories.edit", "categories.deactivate",
        "suppliers.view", "suppliers.create", "suppliers.edit",
        "suppliers.deactivate", "inventory.view", "inventory.manage",
        "reports.view", "users.manage", "audit.view",
        "system.config.view", "system.config.manage"};
    repository.users.emplace("business-admin", credential);

    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);
    const LoginResult login =
        service.login("business-admin", "correct horse battery staple");

    CHECK_NOTHROW(service.authorize(login.sessionToken, "create_product"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "get_users"));
    CHECK_NOTHROW(service.authorize(login.sessionToken, "get_audit_logs"));
    CHECK_NOTHROW(
        service.authorize(login.sessionToken, "update_system_settings"));
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "assign_user_role"),
        ValidationError);
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "get_system_health"),
        ValidationError);
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "create_backup"),
        ValidationError);
    CHECK_THROWS_AS(
        service.authorize(login.sessionToken, "restore_backup"),
        ValidationError);
}

TEST_CASE("users can update their profile and change password securely")
{
    FakeAuthRepository repository;
    UserCredential credential = adminCredential();
    credential.user.email = "admin@example.com";
    repository.users.emplace("admin", credential);
    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);
    const LoginResult login =
        service.login("admin", "correct horse battery staple");

    const User updated = service.updateMyProfile(
        login.sessionToken, " Updated Name ", "new@example.com");
    CHECK(updated.fullName == "Updated Name");
    CHECK(updated.email == "new@example.com");
    CHECK(repository.users.at("admin").user.email == "new@example.com");
    CHECK_THROWS_AS(
        service.updateMyProfile(login.sessionToken, "Name", "not-an-email"),
        ValidationError);

    CHECK_THROWS_AS(service.changePassword(
                        login.sessionToken, "incorrect",
                        "another long password"),
                    ValidationError);
    service.changePassword(login.sessionToken, "correct horse battery staple",
                           "another long password");
    CHECK_FALSE(service.currentSession(login.sessionToken));
    CHECK_NOTHROW(service.login("admin", "another long password"));
}

TEST_CASE("initial administrator provisioning validates input and hashes password")
{
    FakeAuthRepository repository;
    FakePasswordHasher passwordHasher;
    AuthenticationService service(repository, passwordHasher);

    CHECK_THROWS_WITH_AS(
        service.createInitialAdministrator("ab", "long enough password", "Admin"),
        "Username must be 3 to 100 characters.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.createInitialAdministrator("admin", "short", "Admin"),
        "Password must be 12 to 128 characters.", ValidationError);
    service.createInitialAdministrator(
        "admin", "correct horse battery staple", "Inventory Admin");
    CHECK(repository.administratorCreated);
    CHECK(repository.createdUsername == "admin");
    CHECK(repository.createdHash ==
          "fake-hash:correct horse battery staple");
}
