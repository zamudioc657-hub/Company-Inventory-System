#include <doctest/doctest.h>

#include <stdexcept>

#include "FakeCategoryRepository.h"
#include "desktop/CategoryActions.h"

namespace
{
    struct Fixture
    {
        FakeCategoryRepository repository;
        CategoryService service{repository};
        MessageHandler handler;

        Fixture()
        {
            registerCategoryActions(
                handler, [this]() -> CategoryService& { return service; });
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

TEST_CASE("category actions create, list, update and deactivate")
{
    Fixture fixture;
    const auto created = fixture.call(
        R"({"id":"1","action":"create_category","data":{"name":"Tools","description":"Hand tools"}})");
    REQUIRE(ok(created));
    CHECK(created.find("data")->find("name")->string == "Tools");
    CHECK(created.find("data")->find("active")->boolean);
    CHECK(created.find("data")->find("productCount")->number == 0);

    const auto listed = fixture.call(
        R"({"id":"2","action":"list_categories"})");
    REQUIRE(ok(listed));
    REQUIRE(listed.find("data")->find("categories")->array.size() == 1);

    const auto updated = fixture.call(
        R"({"id":"3","action":"update_category","data":{"id":1,"name":"Workshop"}})");
    REQUIRE(ok(updated));
    CHECK(updated.find("data")->find("name")->string == "Workshop");

    const auto deactivated = fixture.call(
        R"({"id":"4","action":"deactivate_category","data":{"id":1}})");
    CHECK(ok(deactivated));
    const auto activeOnly = fixture.call(
        R"({"id":"5","action":"list_categories","data":{"includeInactive":false}})");
    CHECK(activeOnly.find("data")->find("categories")->array.empty());
}

TEST_CASE("category actions return validation and not-found errors")
{
    Fixture fixture;
    const auto emptyName = fixture.call(
        R"({"id":"1","action":"create_category","data":{"name":"  "}})");
    CHECK_FALSE(ok(emptyName));
    CHECK(emptyName.getString("error") == "Category name is required.");

    const auto missingId = fixture.call(
        R"({"id":"2","action":"deactivate_category","data":{"id":7}})");
    CHECK_FALSE(ok(missingId));
    CHECK(missingId.getString("error") == "Category not found.");

    const auto malformed = fixture.call(
        R"({"id":"3","action":"list_categories","data":{"includeInactive":"yes"}})");
    CHECK_FALSE(ok(malformed));
}
