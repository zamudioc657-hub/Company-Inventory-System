#pragma once

#include <optional>
#include <string>
#include <vector>

#include "domain/InventoryBatch.h"
#include "domain/StockMovement.h"

class IStockMovementRepository
{
public:
    virtual ~IStockMovementRepository() = default;

    // IN/OUT quantities are positive amounts; ADJUSTMENT is the desired
    // on-hand quantity. The stock update and history insert are atomic.
    // When expectedQuantity is set, nothing is saved unless the on-hand
    // quantity still equals it. When issuance is set (stock out of an
    // ammunition product only), the issuance and its batch allocations are
    // saved in the same transaction.
    virtual StockMovement recordMovement(
        int productId, MovementType type, int quantity,
        const std::string& referenceNumber, const std::string& notes,
        const StockBatchDetails& batch,
        const std::optional<int>& expectedQuantity = std::nullopt,
        const std::optional<AmmunitionIssuance>& issuance =
            std::nullopt) = 0;

    virtual std::vector<StockMovement> getByProduct(int productId) = 0;
    virtual std::vector<StockMovement> getRecent() = 0;
    virtual std::vector<InventoryBatch> getBatches(int productId) = 0;
};
