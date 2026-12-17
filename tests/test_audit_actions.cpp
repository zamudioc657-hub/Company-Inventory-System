#include <doctest/doctest.h>

#include "FakeAuthRepository.h"
#include "application/AuditService.h"
#include "desktop/AuditActions.h"
#include "desktop/Json.h"
#include "desktop/MessageHandler.h"

namespace
{
    class FakeAuditRepository final : public IAuditRepository
    {
    public:
        int requestedLimit{};

        void add(const AuditEntry&) override {}

        std::vector<AuditEntry> listRecent(int limit) override
        {
            requestedLimit = limit;
            return {};
        }
    };

    class AuthenticationFixture
    {
    public:
        explicit AuthenticationFixture(const std::string& role)
            : service(repository, passwordHasher)
        {
            UserCredential credential;
            credential.user.id = 1;
            credential.user.username = role;
            credential.user.fullName = role;
            credential.user.role = role;
            credential.user.permissions = {"audit.view"};
            credential.passwordHash =
                "fake-hash:correct horse battery staple";
            repository.users.emplace(role, credential);
            token = service.login(
                role, "correct horse battery staple").sessionToken;
        }

        FakeAuthRepository repository;
        FakePasswordHasher passwordHasher;
        AuthenticationService service;
        std::string token;
    };

    std::string invokeAuditAction(AuthenticationService& authentication,
                                  AuditService& auditService,
                                  const std::string& token, int limit)
    {
        MessageHandler handler;
        registerAuditActions(
            handler,
            [&]() -> AuditService& { return auditService; },
            [&]() -> AuthenticationService& { return authentication; });
        return handler.handle(
            "{\"id\":\"1\",\"action\":\"get_audit_logs\",\"data\":{"
            "\"sessionToken\":" + json::quote(token) +
            ",\"limit\":" + std::to_string(limit) + "}}");
    }
}

TEST_CASE("admin audit access is capped and uses the trusted session role")
{
    AuthenticationFixture authentication("admin");
    FakeAuditRepository repository;
    AuditService auditService(repository);

    const auto response = json::parse(invokeAuditAction(
        authentication.service, auditService, authentication.token, 500));

    REQUIRE(response);
    REQUIRE(response->find("ok")->boolean);
    CHECK(repository.requestedLimit == 100);
}

TEST_CASE("super admin audit access can request the full bounded history")
{
    AuthenticationFixture authentication("super_admin");
    FakeAuditRepository repository;
    AuditService auditService(repository);

    const auto response = json::parse(invokeAuditAction(
        authentication.service, auditService, authentication.token, 500));

    REQUIRE(response);
    REQUIRE(response->find("ok")->boolean);
    CHECK(repository.requestedLimit == 500);
}

TEST_CASE("staff cannot invoke audit history even with a forged grant")
{
    AuthenticationFixture authentication("staff");
    FakeAuditRepository repository;
    AuditService auditService(repository);

    const auto response = json::parse(invokeAuditAction(
        authentication.service, auditService, authentication.token, 100));

    REQUIRE(response);
    CHECK_FALSE(response->find("ok")->boolean);
    CHECK(repository.requestedLimit == 0);
}
