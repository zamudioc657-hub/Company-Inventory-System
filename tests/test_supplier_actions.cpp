#include <doctest/doctest.h>

#include "FakeSupplierRepository.h"
#include "desktop/SupplierActions.h"

namespace
{
    struct Fixture
    {
        FakeSupplierRepository repository;
        SupplierService service{repository};
        MessageHandler handler;

        Fixture()
        {
            registerSupplierActions(
                handler, [this]() -> SupplierService& { return service; });
        }

        json::Value call(const std::string& request)
        {
            const auto response = json::parse(handler.handle(request));
            REQUIRE(response);
            return *response;
        }
    };

    bool ok(const json::Value& response)
    {
        const json::Value* value = response.find("ok");
        return value && value->boolean;
    }
}

TEST_CASE("supplier actions create, list, get, update and deactivate")
{
    Fixture fixture;
    const auto created = fixture.call(
        R"({"id":"1","action":"create_supplier","data":{"name":"Acme","contactName":"Alex","email":"a@example.test","phone":"555-0100","address":"10 Main"}})");
    REQUIRE(ok(created));
    CHECK(created.find("data")->find("contactName")->string == "Alex");
    CHECK(created.find("data")->find("active")->boolean);

    const auto listed = fixture.call(
        R"({"id":"2","action":"list_suppliers"})");
    REQUIRE(ok(listed));
    REQUIRE(listed.find("data")->find("suppliers")->array.size() == 1);

    const auto fetched = fixture.call(
        R"({"id":"3","action":"get_supplier","data":{"id":1}})");
    REQUIRE(ok(fetched));
    CHECK(fetched.find("data")->find("address")->string == "10 Main");

    const auto updated = fixture.call(
        R"({"id":"4","action":"update_supplier","data":{"id":1,"name":"Acme Inc"}})");
    REQUIRE(ok(updated));
    CHECK(updated.find("data")->find("name")->string == "Acme Inc");

    const auto deactivated = fixture.call(
        R"({"id":"5","action":"deactivate_supplier","data":{"id":1}})");
    CHECK(ok(deactivated));
    const auto activeOnly = fixture.call(
        R"({"id":"6","action":"list_suppliers","data":{"includeInactive":false}})");
    CHECK(activeOnly.find("data")->find("suppliers")->array.empty());
}

TEST_CASE("supplier actions return validation and not-found failures")
{
    Fixture fixture;
    const auto missingName = fixture.call(
        R"({"id":"1","action":"create_supplier","data":{"name":" "}})");
    CHECK_FALSE(ok(missingName));
    CHECK(missingName.getString("error") == "Supplier name is required.");

    const auto unknown = fixture.call(
        R"({"id":"2","action":"get_supplier","data":{"id":8}})");
    CHECK_FALSE(ok(unknown));
    CHECK(unknown.getString("error") == "Supplier not found.");

    const auto malformed = fixture.call(
        R"({"id":"3","action":"list_suppliers","data":{"includeInactive":"yes"}})");
    CHECK_FALSE(ok(malformed));
}
