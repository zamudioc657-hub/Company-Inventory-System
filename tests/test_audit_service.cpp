#include <doctest/doctest.h>

#include "application/AuditService.h"
#include "desktop/Json.h"

namespace
{
    class FakeAuditRepository final : public IAuditRepository
    {
    public:
        std::vector<AuditEntry> entries;
        int requestedLimit{};

        void add(const AuditEntry& entry) override
        {
            entries.push_back(entry);
        }

        std::vector<AuditEntry> listRecent(int limit) override
        {
            requestedLimit = limit;
            return entries;
        }
    };
}

TEST_CASE("audit records allowlisted event fields, not submitted details")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto request = json::parse(
        R"({"id":12,"name":"Sensitive product details","password":"secret"})");
    REQUIRE(request);

    service.recordAction(
        7, "create_product", *request,
        R"({"id":42,"name":"Sensitive product details"})");

    REQUIRE(repository.entries.size() == 1);
    const AuditEntry& entry = repository.entries.front();
    CHECK(entry.actorUserId == 7);
    CHECK(entry.action == "product.create");
    CHECK(entry.entityType == "product");
    CHECK(entry.entityId == "42");
    CHECK(entry.description == "Created product");
    CHECK(entry.description.find("secret") == std::string::npos);
    CHECK(entry.description.find("Sensitive") == std::string::npos);
}

TEST_CASE("audit events use requested entity ids and avoid payload contents")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto request = json::parse(
        R"({"id":23,"notes":"private stock note","quantity":100})");
    REQUIRE(request);

    service.recordAction(9, "deactivate_supplier", *request, "{}");

    REQUIRE(repository.entries.size() == 1);
    CHECK(repository.entries.front().action == "supplier.deactivate");
    CHECK(repository.entries.front().entityId == "23");
    CHECK(repository.entries.front().description == "Deactivated supplier");

    service.recordAction(9, "unmapped_action", *request, "{}");
    CHECK(repository.entries.size() == 1);
}

TEST_CASE("audit query bounds the requested result count")
{
    FakeAuditRepository repository;
    AuditService service(repository);

    service.listRecent(-20);
    CHECK(repository.requestedLimit == 1);
    service.listRecent(9000);
    CHECK(repository.requestedLimit == 500);
}

TEST_CASE("backup audit entries store only backup filenames")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto request = json::parse(R"({"sessionToken":"not-an-audit-field"})");
    REQUIRE(request);

    service.recordAction(
        13, "create_backup", *request,
        R"({"fileName":"inventory_db_20261204_080000_1_100_0.sql"})");

    REQUIRE(repository.entries.size() == 1);
    CHECK(repository.entries.front().action == "system.backup.create");
    CHECK(repository.entries.front().entityType == "backup");
    CHECK(repository.entries.front().entityId ==
          "inventory_db_20261204_080000_1_100_0.sql");
    CHECK(repository.entries.front().description == "Created database backup");
}

TEST_CASE("general settings audit records a fixed system identifier")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto request = json::parse(R"({"companyName":"Sensitive value"})");
    REQUIRE(request);

    service.recordAction(21, "update_system_settings", *request,
                         R"({"saved":true,"companyName":"Sensitive value"})");

    REQUIRE(repository.entries.size() == 1);
    CHECK(repository.entries.front().action == "system.settings.update");
    CHECK(repository.entries.front().entityType == "system");
    CHECK(repository.entries.front().entityId == "general");
    CHECK(repository.entries.front().description ==
          "Updated general system settings");
}

TEST_CASE("audit records safe before and after values for admin changes")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto roleRequest = json::parse(R"({"id":8})");
    REQUIRE(roleRequest);

    service.recordAction(
        21, "assign_user_role", *roleRequest,
        R"({"id":8,"role":"admin","previousRole":"staff"})");
    service.recordAction(21, "deactivate_product", *roleRequest,
                         R"({"id":8})");
    service.recordAction(
        21, "set_role_permissions", *roleRequest,
        R"({"role":"staff","previousPermissions":["inventory.view"],"newPermissions":["inventory.manage"]})");
    service.recordAction(21, "deactivate_user", *roleRequest, R"({"id":8})");
    service.recordAction(21, "activate_user", *roleRequest, R"({"id":8})");

    REQUIRE(repository.entries.size() == 5);
    CHECK(repository.entries[0].previousValue == "staff");
    CHECK(repository.entries[0].newValue == "admin");
    CHECK(repository.entries[1].previousValue == "Active");
    CHECK(repository.entries[1].newValue == "Inactive");
    CHECK(repository.entries[2].previousValue == "inventory.view");
    CHECK(repository.entries[2].newValue == "inventory.manage");
    CHECK(repository.entries[3].previousValue == "Active");
    CHECK(repository.entries[3].newValue == "Inactive");
    CHECK(repository.entries[4].previousValue == "Inactive");
    CHECK(repository.entries[4].newValue == "Active");
}

TEST_CASE("customer audit events exclude identity and payment references")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto verifyRequest = json::parse(
        R"({"customerId":17,"reference":"private identity reference"})");
    REQUIRE(verifyRequest);

    service.recordAction(
        9, "update_customer_verification", *verifyRequest,
        R"({"id":17,"verificationStatus":"VERIFIED","verificationReference":"private identity reference"})");

    REQUIRE(repository.entries.size() == 1);
    CHECK(repository.entries[0].actorUserId == 9);
    CHECK(repository.entries[0].action == "customer.verification.update");
    CHECK(repository.entries[0].entityId == "17");
    CHECK(repository.entries[0].newValue == "VERIFIED");
    CHECK(repository.entries[0].description.find("private") ==
          std::string::npos);

    auto paymentRequest = json::parse(
        R"({"transactionId":55,"reference":"sensitive payment reference"})");
    REQUIRE(paymentRequest);
    service.recordAction(
        9, "record_customer_payment", *paymentRequest,
        R"({"id":81,"reference":"sensitive payment reference"})");
    REQUIRE(repository.entries.size() == 2);
    CHECK(repository.entries[1].action == "customer.payment.create");
    CHECK(repository.entries[1].entityId == "81");
    CHECK(repository.entries[1].description.find("sensitive") ==
          std::string::npos);
}

TEST_CASE("failed password changes are audited without submitted secrets")
{
    FakeAuditRepository repository;
    AuditService service(repository);
    auto request = json::parse(
        R"({"currentPassword":"secret-old","newPassword":"secret-new","sessionToken":"opaque-token"})");
    REQUIRE(request);

    service.recordAction(7, "change_my_password", *request,
                         R"({"actionFailed":true})");

    REQUIRE(repository.entries.size() == 1);
    CHECK(repository.entries.front().action == "user.password.change.failed");
    CHECK(repository.entries.front().entityId == "7");
    CHECK(repository.entries.front().description ==
          "Failed account password change");
    CHECK(repository.entries.front().description.find("secret") ==
          std::string::npos);
    CHECK(repository.entries.front().previousValue.empty());
    CHECK(repository.entries.front().newValue.empty());
}
