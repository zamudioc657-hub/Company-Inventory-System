#include <doctest/doctest.h>

#include <stdexcept>

#include "desktop/DashboardActions.h"

namespace
{
    class FakeDashboardRepository : public IDashboardRepository
    {
    public:
        DashboardStats stats;
        DashboardStats getStats() override { return stats; }
    };
}

TEST_CASE("get_dashboard returns the figures supplied by the service")
{
    FakeDashboardRepository repo;
    repo.stats.totalProducts = 12;
    repo.stats.activeProducts = 10;
    repo.stats.lowStockProducts = 2;
    repo.stats.totalSuppliers = 4;
    repo.stats.totalCategories = 6;
    repo.stats.criticalStockProducts = 1;
    repo.stats.totalStockValue = "123456789.45";
    repo.stats.lowStock.push_back({7, "CHR-001", "Chair \"XL\"", 1, 5});
    repo.stats.criticalStock.push_back({8, "TBL-001", "Empty table", 0, 3});
    repo.stats.recentlyAddedProducts.push_back(
        {9, "LMP-001", "Desk lamp", 4, "2026-12-03 14:00:00"});
    repo.stats.recentMovements.push_back(
        {10, 7, "Chair \"XL\"", "CHR-001", "IN", 20, "PO-9",
         "2026-12-03 14:01:00"});
    repo.stats.movementSummaries.push_back({"IN", 6, 125});
    repo.stats.movementSummaries.push_back({"OUT", 3, 47});

    DashboardService service(repo);
    MessageHandler handler;
    registerDashboardActions(handler, [&]() -> DashboardService& { return service; });

    auto response = json::parse(handler.handle(R"({"id":"1","action":"get_dashboard"})"));
    REQUIRE(response);
    REQUIRE(response->find("ok")->boolean);

    const json::Value* d = response->find("data");
    REQUIRE(d);
    CHECK(d->find("totalProducts")->number == 12);
    CHECK(d->find("activeProducts")->number == 10);
    CHECK(d->find("lowStockProducts")->number == 2);
    CHECK(d->find("totalSuppliers")->number == 4);
    CHECK(d->find("totalCategories")->number == 6);
    CHECK(d->find("criticalStockProducts")->number == 1);
    CHECK(d->getString("totalStockValue") == "123456789.45");

    const json::Value* low = d->find("lowStock");
    REQUIRE(low);
    REQUIRE(low->array.size() == 1);
    CHECK(low->array[0].getString("name") == "Chair \"XL\"");
    CHECK(low->array[0].find("reorderLevel")->number == 5);

    const json::Value* critical = d->find("criticalStock");
    REQUIRE(critical);
    REQUIRE(critical->array.size() == 1);
    CHECK(critical->array[0].getString("sku") == "TBL-001");

    const json::Value* recentProducts = d->find("recentlyAddedProducts");
    REQUIRE(recentProducts);
    REQUIRE(recentProducts->array.size() == 1);
    CHECK(recentProducts->array[0].getString("createdAt") ==
          "2026-12-03 14:00:00");

    const json::Value* recentMovements = d->find("recentMovements");
    REQUIRE(recentMovements);
    REQUIRE(recentMovements->array.size() == 1);
    CHECK(recentMovements->array[0].getString("type") == "IN");
    CHECK(recentMovements->array[0].find("quantityChange")->number == 20);
    CHECK(recentMovements->array[0].getString("referenceNumber") == "PO-9");

    const json::Value* summaries = d->find("movementSummaries");
    REQUIRE(summaries);
    REQUIRE(summaries->array.size() == 2);
    CHECK(summaries->array[0].getString("type") == "IN");
    CHECK(summaries->array[0].find("count")->number == 6);
    CHECK(summaries->array[0].find("units")->number == 125);
}

TEST_CASE("get_dashboard reports an unavailable database as an error")
{
    MessageHandler handler;
    registerDashboardActions(handler, []() -> DashboardService&
                             { throw std::runtime_error("Database is down."); });

    auto response = json::parse(handler.handle(R"({"id":"1","action":"get_dashboard"})"));
    REQUIRE(response);
    CHECK_FALSE(response->find("ok")->boolean);
    CHECK(response->getString("error") == "Database is down.");
}
