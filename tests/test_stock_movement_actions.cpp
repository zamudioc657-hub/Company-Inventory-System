#include <doctest/doctest.h>

#include <stdexcept>

#include "FakeProductRepository.h"
#include "FakeStockMovementRepository.h"
#include "desktop/StockMovementActions.h"

namespace
{
    struct Fixture
    {
        FakeStockMovementRepository repository;
        StockMovementService service{repository};
        FakeProductRepository productRepository;
        ProductService productService{productRepository};
        MessageHandler handler;

        Fixture()
        {
            repository.products.emplace(
                1, FakeStockMovementRepository::ProductState{
                       "Office Chair", "CHR-001", 100, true});
            Product product;
            product.id = 1;
            product.sku = "CHR-001";
            product.name = "Office Chair";
            productRepository.products.emplace(1, product);
            registerStockMovementActions(
                handler, [this]() -> StockMovementService& { return service; },
                [this]() -> ProductService& { return productService; });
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

TEST_CASE("stock movement actions record and return filtered history")
{
    Fixture fixture;
    const auto recorded = fixture.call(
        R"({"id":"1","action":"record_stock_movement","data":{"productId":1,"type":"IN","quantity":20,"referenceNumber":"PO-1","notes":"Delivery"}})");
    REQUIRE(ok(recorded));
    CHECK(recorded.find("data")->find("quantityChange")->number == 20);
    CHECK(recorded.find("data")->find("sku")->string == "CHR-001");

    const auto batched = fixture.call(
        R"({"id":"batch","action":"record_stock_movement","data":{"productId":1,"type":"IN","quantity":2,"batchNumber":"LOT-1","manufacturingDate":"2026-01-01","expirationDate":"2027-01-01","supplierReference":"INV-1"}})");
    REQUIRE(ok(batched));
    CHECK(batched.find("data")->find("batchDetails")->string == "LOT-1");

    const auto history = fixture.call(
        R"({"id":"2","action":"get_stock_movements","data":{"productId":1}})");
    REQUIRE(ok(history));
    CHECK(history.find("data")->find("movements")->array.size() == 2);

    const auto batches = fixture.call(
        R"({"id":"3","action":"get_stock_batches","data":{"productId":1}})");
    REQUIRE(ok(batches));
    REQUIRE(batches.find("data")->find("batches")->array.size() == 1);
    CHECK(batches.find("data")->find("batches")->array.front()
              .find("supplierReference")->string == "INV-1");
}

TEST_CASE("stock movement actions reject invalid payloads")
{
    Fixture fixture;
    const auto badType = fixture.call(
        R"({"id":"1","action":"record_stock_movement","data":{"productId":1,"type":"TRANSFER","quantity":1}})");
    CHECK_FALSE(ok(badType));
    const auto fraction = fixture.call(
        R"({"id":"2","action":"record_stock_movement","data":{"productId":1,"type":"IN","quantity":1.5}})");
    CHECK_FALSE(ok(fraction));
    const auto missingProduct = fixture.call(
        R"({"id":"3","action":"record_stock_movement","data":{"productId":99,"type":"IN","quantity":1}})");
    CHECK_FALSE(ok(missingProduct));
    const auto badBatchDate = fixture.call(
        R"({"id":"4","action":"record_stock_movement","data":{"productId":1,"type":"IN","quantity":1,"batchNumber":"LOT-1","expirationDate":"2025-02-30"}})");
    CHECK_FALSE(ok(badBatchDate));
}

TEST_CASE("ammunition package movements convert exactly to individual units")
{
    Fixture fixture;
    AmmunitionDetails details;
    details.manufacturer = "Example Arms";
    details.caliber = "9mm";
    details.productType = "FMJ";
    details.packagingUnit = "case";
    details.unitsPerPackage = 50;
    fixture.productRepository.products.at(1).ammunition = details;

    const auto missingLot = fixture.call(
        R"({"id":"0","action":"record_stock_movement","data":{"productId":1,)"
        R"("type":"IN","quantity":1,"quantityUnit":"units"}})");
    CHECK_FALSE(ok(missingLot));
    CHECK(fixture.repository.movementCount() == 0);

    const auto recorded = fixture.call(
        R"({"id":"1","action":"record_stock_movement","data":{"productId":1,)"
        R"("type":"IN","quantity":2,"quantityUnit":"packages",)"
        R"("batchNumber":"LOT-1"}})");
    REQUIRE(ok(recorded));
    CHECK(recorded.find("data")->find("quantityChange")->number == 100);
    CHECK(fixture.repository.quantity(1) == 200);

    const auto overflow = fixture.call(
        R"({"id":"2","action":"record_stock_movement","data":{"productId":1,)"
        R"("type":"IN","quantity":2147483647,"quantityUnit":"packages",)"
        R"("batchNumber":"LOT-2"}})");
    CHECK_FALSE(ok(overflow));
    CHECK(fixture.repository.movementCount() == 1);
}

TEST_CASE("stock movement actions report a failing service provider")
{
    MessageHandler handler;
    registerStockMovementActions(
        handler, []() -> StockMovementService&
        { throw std::runtime_error("Database connection failed."); },
        []() -> ProductService&
        { throw std::runtime_error("Database connection failed."); });
    const auto response = json::parse(handler.handle(
        R"({"id":"1","action":"get_stock_movements"})"));
    REQUIRE(response);
    CHECK_FALSE(response->find("ok")->boolean);
    CHECK(response->getString("error") == "Database connection failed.");
}
