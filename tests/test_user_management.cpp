#include <doctest/doctest.h>

#include <algorithm>

#include "FakeAuthRepository.h"
#include "FakeUserManagementRepository.h"
#include "application/ServiceErrors.h"
#include "application/UserManagementService.h"
#include "data/RepositoryErrors.h"
#include "desktop/UserManagementActions.h"

namespace
{
    const User superAdmin{1, "root", "Root", "super_admin",
                          {"users.manage", "roles.manage"}};
    const User admin{2, "boss", "Boss", "admin", {"users.manage"}};
    const User staff{3, "worker", "Worker", "staff", {}};
    const std::string password = "a long enough password";
}

TEST_CASE("user creation validates input and hashes the password")
{
    FakeUsers repository;
    FakePasswordHasher hasher;
    UserManagementService service(repository, hasher);
    const auto create = [&](NewUser request)
    { return service.createUser(superAdmin, request); };

    CHECK_THROWS_AS(create({"ab", "N", password, "staff"}), ValidationError);
    CHECK_THROWS_AS(create({"newbie", "  ", password, "staff"}),
                    ValidationError);
    CHECK_THROWS_AS(create({"newbie", "N", "short", "staff"}),
                    ValidationError);
    CHECK_THROWS_AS(create({"newbie", "N", password, "owner"}),
                    ValidationError);
    CHECK_THROWS_AS(create({"worker", "N", password, "staff"}),
                    ValidationError);
    CHECK(repository.accounts.size() == 3);

    const UserAccount created =
        create({" newbie ", " New Person ", password, "admin"});
    CHECK(created.username == "newbie");
    CHECK(created.fullName == "New Person");
    CHECK_THROWS_AS(
        service.createUser(superAdmin,
                           {"newmail", "Name", password, "staff",
                            "invalid-email"}),
        ValidationError);
    CHECK(repository.storedHash == "fake-hash:" + password);
}

TEST_CASE("role limits stop privilege escalation")
{
    FakeUsers repository;
    FakePasswordHasher hasher;
    UserManagementService service(repository, hasher);

    CHECK_THROWS_AS(service.listUsers(staff), ValidationError);
    CHECK_THROWS_AS(
        service.createUser(staff, {"evil", "E", password, "super_admin"}),
        ValidationError);
    CHECK_THROWS_AS(
        service.createUser(admin, {"evil", "E", password, "admin"}),
        ValidationError);
    CHECK_THROWS_AS(service.updateUser(admin, 1, "Changed"), ValidationError);
    CHECK_THROWS_AS(service.deactivateUser(admin, 1), ValidationError);
    CHECK_THROWS_AS(service.assignRole(admin, 3, "admin"), ValidationError);
    CHECK(service.assignableRoles(admin) ==
          std::vector<std::string>{"staff"});

    CHECK_NOTHROW(
        service.createUser(admin, {"helper", "H", password, "staff"}));
    CHECK_NOTHROW(service.deactivateUser(admin, 3));
}

TEST_CASE("own and ineligible accounts are protected")
{
    FakeUsers repository;
    FakePasswordHasher hasher;
    UserManagementService service(repository, hasher);

    CHECK_THROWS_AS(service.deactivateUser(superAdmin, 1), ValidationError);
    CHECK_THROWS_AS(service.assignRole(superAdmin, 1, "staff"),
                    ValidationError);
    CHECK_THROWS_AS(service.deactivateUser(superAdmin, 99), NotFoundError);
    service.deactivateUser(superAdmin, 3);
    CHECK_THROWS_AS(service.deactivateUser(superAdmin, 3), ValidationError);
    CHECK_THROWS_AS(service.assignRole(superAdmin, 3, "admin"),
                    ValidationError);
    CHECK_NOTHROW(service.activateUser(superAdmin, 3));
    CHECK(repository.accounts.at(2).active);
    CHECK_THROWS_AS(service.activateUser(superAdmin, 3), ValidationError);
    CHECK(service.assignRole(superAdmin, 2, "staff").role == "staff");
}

TEST_CASE("role permission changes protect core access and Super Admin")
{
    FakeUsers repository;
    FakePasswordHasher hasher;
    UserManagementService service(repository, hasher);

    CHECK_THROWS_AS(service.rolePermissions(admin), ValidationError);
    CHECK_THROWS_AS(service.updateRolePermissions(
                        superAdmin, "super_admin", {"dashboard.view"}),
                    ValidationError);
    CHECK_THROWS_AS(service.updateRolePermissions(
                        superAdmin, "admin", {"products.view"}),
                    ValidationError);
    CHECK_THROWS_AS(service.updateRolePermissions(
                        superAdmin, "admin",
                        {"dashboard.view", "backup.restore"}),
                    ValidationError);
    CHECK_THROWS_AS(service.updateRolePermissions(
                        superAdmin, "staff",
                        {"dashboard.view", "users.manage"}),
                    ValidationError);

    // Staff must not regain direct product/inventory management.
    for (const char* reserved : {"products.create", "products.edit",
                                 "products.deactivate", "inventory.manage",
                                 "customers.manage"})
        CHECK_THROWS_AS(service.updateRolePermissions(
                            superAdmin, "staff",
                            {"dashboard.view", reserved}),
                        ValidationError);
    // ...while Admin may still hold them.
    CHECK_NOTHROW(service.updateRolePermissions(
        superAdmin, "admin",
        {"dashboard.view", "users.manage", "products.create",
         "products.edit", "products.deactivate", "inventory.manage"}));

    CHECK_NOTHROW(service.updateRolePermissions(
        superAdmin, "staff", {"dashboard.view", "products.view"}));
    CHECK(repository.savedRole == "staff");
    // The two requested grants plus the fixed staff-workflow and
    // own-account grants, which editing must never drop.
    CHECK(repository.savedPermissions.size() == 10);
    const auto saved = [&](const char* permission)
    {
        return std::find(repository.savedPermissions.begin(),
                         repository.savedPermissions.end(), permission) !=
               repository.savedPermissions.end();
    };
    CHECK(saved("staff.assignments.complete"));
    CHECK(saved("account.password.change"));

    // Staff keep working without dashboard.view (they use the staff
    // dashboard); an admin still may not lose it.
    CHECK_NOTHROW(service.updateRolePermissions(superAdmin, "staff", {}));
    CHECK(saved("staff.dashboard.view"));
}

TEST_CASE("user actions take the actor from the session and hide hashes")
{
    FakeUsers repository;
    FakePasswordHasher hasher;
    UserManagementService service(repository, hasher);
    FakeAuthRepository authRepository;
    authRepository.users.emplace(
        "boss", UserCredential{admin, "fake-hash:" + password});
    AuthenticationService authentication(authRepository, hasher);
    const std::string token =
        authentication.login("boss", password).sessionToken;

    CHECK_NOTHROW(authentication.authorize(token, "create_user"));
    CHECK_THROWS_AS(authentication.authorize(token, "assign_user_role"),
                    ValidationError);

    MessageHandler handler;
    registerUserManagementActions(
        handler, [&]() -> UserManagementService& { return service; },
        [&]() -> AuthenticationService& { return authentication; });

    const std::string listed = handler.handle(
        "{\"id\":\"1\",\"action\":\"get_users\",\"data\":"
        "{\"sessionToken\":\"" + token + "\"}}");
    CHECK(listed.find("\"ok\":true") != std::string::npos);
    CHECK(listed.find("hash") == std::string::npos);

    // Claiming a role in the request does not grant it.
    const std::string forged = handler.handle(
        "{\"id\":\"2\",\"action\":\"create_user\",\"data\":"
        "{\"sessionToken\":\"" + token + "\",\"username\":\"evil\","
        "\"fullName\":\"E\",\"password\":\"" + password + "\","
        "\"role\":\"super_admin\",\"actorRole\":\"super_admin\"}}");
    CHECK(forged.find("\"ok\":false") != std::string::npos);
    CHECK(repository.accounts.size() == 3);
}

TEST_CASE("role administration responses include audit before and after values")
{
    FakeUsers repository;
    FakePasswordHasher hasher;
    UserManagementService service(repository, hasher);
    FakeAuthRepository authRepository;
    authRepository.users.emplace(
        "root", UserCredential{superAdmin, "fake-hash:" + password});
    AuthenticationService authentication(authRepository, hasher);
    const std::string token =
        authentication.login("root", password).sessionToken;

    MessageHandler handler;
    registerUserManagementActions(
        handler, [&]() -> UserManagementService& { return service; },
        [&]() -> AuthenticationService& { return authentication; });

    const auto roleResponse = json::parse(handler.handle(
        "{\"id\":\"1\",\"action\":\"assign_user_role\",\"data\":{"
        "\"sessionToken\":" + json::quote(token) +
        ",\"id\":3,\"role\":\"admin\"}}"));
    REQUIRE(roleResponse);
    const json::Value* roleData = roleResponse->find("data");
    REQUIRE(roleData);
    CHECK(roleData->getString("previousRole") == "staff");
    CHECK(roleData->getString("role") == "admin");

    const auto permissionResponse = json::parse(handler.handle(
        "{\"id\":\"2\",\"action\":\"set_role_permissions\",\"data\":{"
        "\"sessionToken\":" + json::quote(token) +
        ",\"role\":\"staff\",\"permissions\":[\"dashboard.view\","
        "\"products.view\"]}}"));
    REQUIRE(permissionResponse);
    const json::Value* permissionData = permissionResponse->find("data");
    REQUIRE(permissionData);
    const json::Value* previous = permissionData->find("previousPermissions");
    const json::Value* updated = permissionData->find("newPermissions");
    REQUIRE(previous);
    REQUIRE(updated);
    CHECK(previous->type == json::Value::Type::Array);
    CHECK(updated->type == json::Value::Type::Array);
    CHECK(previous->array.size() == 2);
    CHECK(updated->array.size() > previous->array.size());
}
