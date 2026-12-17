#include <doctest/doctest.h>

#include <atomic>
#include <thread>
#include <vector>

#include "FakeStockMovementRepository.h"
#include "application/ServiceErrors.h"
#include "application/StockMovementService.h"

TEST_CASE("stock movement sequence keeps quantity and history aligned")
{
    FakeStockMovementRepository repository;
    repository.products.emplace(
        1, FakeStockMovementRepository::ProductState{
               "Office Chair", "CHR-001", 100, true});
    StockMovementService service(repository);

    CHECK(service.recordMovement(1, MovementType::StockIn, 20, "", "").quantityChange
          == 20);
    CHECK(repository.quantity(1) == 120);
    CHECK(service.recordMovement(1, MovementType::StockOut, 30, "", "").quantityChange
          == -30);
    CHECK(repository.quantity(1) == 90);
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockOut, 100, "", ""),
        "Insufficient stock available.", std::runtime_error);
    CHECK(repository.quantity(1) == 90);
    CHECK(service.recordMovement(
              1, MovementType::Adjustment, 85, "COUNT-1", "Cycle count")
              .quantityChange == -5);
    CHECK(repository.quantity(1) == 85);
    REQUIRE(repository.movementCount() == 3);
    CHECK(service.listByProduct(1).size() == 3);
}

TEST_CASE("stock movement rejects invalid ids and quantities before persistence")
{
    FakeStockMovementRepository repository;
    repository.products.emplace(
        1, FakeStockMovementRepository::ProductState{
               "Office Chair", "CHR-001", 100, true});
    StockMovementService service(repository);

    CHECK_THROWS_WITH_AS(
        service.recordMovement(99, MovementType::StockIn, 1, "", ""),
        "Product not found.", std::runtime_error);
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockIn, 0, "", ""),
        "Quantity must be greater than zero.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockOut, -1, "", ""),
        "Quantity cannot be negative.", ValidationError);
    CHECK_THROWS_WITH_AS(
        service.recordMovement(0, MovementType::StockOut, 1, "", ""),
        "Product id must be greater than zero.", ValidationError);
    CHECK(repository.quantity(1) == 100);
    CHECK(repository.movementCount() == 0);
}

TEST_CASE("stock movement validates optional batch details")
{
    FakeStockMovementRepository repository;
    repository.products.emplace(
        1, FakeStockMovementRepository::ProductState{
               "Office Chair", "CHR-001", 0, true});
    StockMovementService service(repository);

    StockBatchDetails batch;
    batch.batchNumber = " LOT-7 ";
    batch.manufacturingDate = "2026-01-01";
    batch.expirationDate = "2027-01-01";
    batch.supplierReference = " INV-42 ";
    const StockMovement received =
        service.recordMovement(1, MovementType::StockIn, 8, "", "", batch);
    CHECK(received.batchDetails == "LOT-7");
    CHECK(repository.getBatches(1).size() == 1);
    CHECK(repository.getBatches(1).front().remainingQuantity == 8);
    CHECK(repository.getBatches(1).front().details.supplierReference ==
          "INV-42");

    batch.expirationDate = "2025-02-30";
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockIn, 1, "", "", batch),
        "Expiration date must be a valid YYYY-MM-DD date.", ValidationError);
    batch.expirationDate = "2025-01-01";
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockIn, 1, "", "", batch),
        "Manufacturing date cannot be after the expiration date.",
        ValidationError);
    batch.expirationDate = "2027-01-01";
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockOut, 1, "", "", batch),
        "Batch details can only be supplied for stock in.", ValidationError);
    CHECK(repository.quantity(1) == 8);
    CHECK(repository.movementCount() == 1);
}

TEST_CASE("stock batch allocation issues earliest unexpired batches first")
{
    const std::vector<StockBatchBalance> balances{
        {10, 2, false}, {11, 5, false}, {12, 6, true}};
    const StockBatchAllocationPlan fefo =
        planStockBatchAllocation(balances, 4, 2, false, true);
    REQUIRE(fefo.complete);
    REQUIRE(fefo.batches.size() == 2);
    CHECK(fefo.batches[0].batchId == 10);
    CHECK(fefo.batches[0].quantity == 2);
    CHECK(fefo.batches[1].batchId == 11);
    CHECK(fefo.batches[1].quantity == 2);
    CHECK(fefo.untrackedQuantity == 0);

    const StockBatchAllocationPlan includingUntracked =
        planStockBatchAllocation(balances, 9, 2, false, true);
    REQUIRE(includingUntracked.complete);
    CHECK(includingUntracked.batches.size() == 2);
    CHECK(includingUntracked.untrackedQuantity == 2);
    CHECK_FALSE(
        planStockBatchAllocation(balances, 10, 2, false, true).complete);

    const StockBatchAllocationPlan adjustment =
        planStockBatchAllocation(balances, 4, 2, true, false);
    REQUIRE(adjustment.complete);
    CHECK(adjustment.untrackedQuantity == 2);
    REQUIRE(adjustment.batches.size() == 1);
    CHECK(adjustment.batches.front().batchId == 10);
    CHECK(adjustment.batches.front().quantity == 2);
}

TEST_CASE("failed movement insertion leaves stock and history unchanged")
{
    FakeStockMovementRepository repository;
    repository.products.emplace(
        1, FakeStockMovementRepository::ProductState{
               "Office Chair", "CHR-001", 100, true});
    StockMovementService service(repository);
    repository.failInsert = true;

    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockIn, 20, "", ""),
        "Movement insert failed.", std::runtime_error);
    CHECK(repository.quantity(1) == 100);
    CHECK(repository.movementCount() == 0);
}

TEST_CASE("concurrent stock outs cannot overspend available stock")
{
    FakeStockMovementRepository repository;
    repository.products.emplace(
        1, FakeStockMovementRepository::ProductState{
               "Office Chair", "CHR-001", 100, true});
    StockMovementService service(repository);
    std::atomic<int> succeeded{0};
    std::atomic<int> rejected{0};
    std::vector<std::thread> workers;

    for (int i = 0; i < 20; ++i)
    {
        workers.emplace_back([&]
        {
            try
            {
                service.recordMovement(1, MovementType::StockOut, 10, "", "");
                ++succeeded;
            }
            catch (const std::runtime_error&)
            {
                ++rejected;
            }
        });
    }
    for (std::thread& worker : workers)
        worker.join();

    CHECK(succeeded == 10);
    CHECK(rejected == 10);
    CHECK(repository.quantity(1) == 0);
    CHECK(repository.movementCount() == 10);
}

TEST_CASE("stock movement service reports database connection failures")
{
    class FailingRepository : public IStockMovementRepository
    {
    public:
        StockMovement recordMovement(
            int, MovementType, int, const std::string&,
            const std::string&, const StockBatchDetails&,
            const std::optional<int>&,
            const std::optional<AmmunitionIssuance>&) override
        {
            throw std::runtime_error("Database connection failed.");
        }
        std::vector<StockMovement> getByProduct(int) override
        {
            throw std::runtime_error("Database connection failed.");
        }
        std::vector<StockMovement> getRecent() override
        {
            throw std::runtime_error("Database connection failed.");
        }
        std::vector<InventoryBatch> getBatches(int) override
        {
            throw std::runtime_error("Database connection failed.");
        }
    };

    FailingRepository repository;
    StockMovementService service(repository);
    CHECK_THROWS_WITH_AS(
        service.recordMovement(1, MovementType::StockIn, 1, "", ""),
        "Database connection failed.", std::runtime_error);
}

TEST_CASE("a stock count based on an outdated quantity is not saved")
{
    FakeStockMovementRepository repository;
    repository.products[1] = {"Chair", "CHR-1", 100, true};
    StockMovementService service(repository);

    service.recordMovement(1, MovementType::StockOut, 10, "", "");
    CHECK_THROWS(service.recordMovement(
        1, MovementType::Adjustment, 105, "", "", {}, 100));
    CHECK(repository.quantity(1) == 90);
    CHECK_NOTHROW(service.recordMovement(
        1, MovementType::Adjustment, 95, "", "", {}, 90));
    CHECK(repository.quantity(1) == 95);
}

TEST_CASE("ammunition issuance is validated before persistence")
{
    FakeStockMovementRepository repository;
    repository.products.emplace(
        1, FakeStockMovementRepository::ProductState{
               "9mm FMJ", "AMM-001", 100, true});
    StockMovementService service(repository);

    AmmunitionIssuance customer{"CUSTOMER", 5, std::nullopt, 2};
    AmmunitionIssuance noCustomer{"CUSTOMER", std::nullopt, std::nullopt, 2};
    AmmunitionIssuance noEmployee{"RANGE_CONSUMPTION", std::nullopt,
                                  std::nullopt, 0};
    AmmunitionIssuance range{"RANGE_CONSUMPTION", std::nullopt,
                             std::nullopt, 2};

    CHECK_THROWS_AS(service.recordMovement(1, MovementType::StockOut, 10, "",
                                           "", {}, std::nullopt, noCustomer),
                    ValidationError);
    CHECK_THROWS_AS(service.recordMovement(1, MovementType::StockOut, 10, "",
                                           "", {}, std::nullopt, noEmployee),
                    ValidationError);
    CHECK_THROWS_AS(service.recordMovement(1, MovementType::StockIn, 10, "",
                                           "", {}, std::nullopt, customer),
                    ValidationError);
    CHECK(repository.movementCount() == 0);

    service.recordMovement(1, MovementType::StockOut, 10, "", "", {},
                           std::nullopt, range);
    REQUIRE(repository.lastIssuance);
    CHECK(repository.lastIssuance->type == "RANGE_CONSUMPTION");
    CHECK(repository.quantity(1) == 90);
}
