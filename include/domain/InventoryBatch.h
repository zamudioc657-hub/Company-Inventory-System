#pragma once

#include <string>
#include <vector>

struct StockBatchDetails
{
    std::string batchNumber;
    std::string manufacturingDate;
    std::string expirationDate;
    std::string supplierReference;
};

struct InventoryBatch
{
    long long id{};
    int productId{};
    std::string productName;
    std::string sku;
    StockBatchDetails details;
    int receivedQuantity{};
    int remainingQuantity{};
    std::string receivedAt;
};

struct StockBatchBalance
{
    long long id{};
    int remaining{};
    bool expired{};
};

struct StockBatchAllocation
{
    long long batchId{};
    int quantity{};
};

struct StockBatchAllocationPlan
{
    bool complete{};
    int untrackedQuantity{};
    std::vector<StockBatchAllocation> batches;
};

// The repository supplies batches in FEFO order.
inline StockBatchAllocationPlan planStockBatchAllocation(
    const std::vector<StockBatchBalance>& batches, int requested,
    int untrackedAvailable, bool includeExpired, bool batchesFirst)
{
    StockBatchAllocationPlan plan;
    int remaining = requested;

    const auto allocateUntracked = [&]
    {
        plan.untrackedQuantity =
            remaining < untrackedAvailable ? remaining : untrackedAvailable;
        remaining -= plan.untrackedQuantity;
    };
    const auto allocateBatches = [&]
    {
        for (const StockBatchBalance& batch : batches)
        {
            if ((!includeExpired && batch.expired) || remaining == 0)
                continue;
            const int allocated =
                remaining < batch.remaining ? remaining : batch.remaining;
            if (allocated > 0)
            {
                plan.batches.push_back({batch.id, allocated});
                remaining -= allocated;
            }
        }
    };

    if (batchesFirst)
    {
        allocateBatches();
        allocateUntracked();
    }
    else
    {
        allocateUntracked();
        allocateBatches();
    }
    plan.complete = remaining == 0;
    return plan;
}
