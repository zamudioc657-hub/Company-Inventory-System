#pragma once

#include <string>
#include <vector>

#include "data/IStockMovementRepository.h"

class StockMovementService
{
public:
    explicit StockMovementService(IStockMovementRepository& repository);

    StockMovement recordMovement(
        int productId, MovementType type, int quantity,
        std::string referenceNumber, std::string notes,
        StockBatchDetails batch = {},
        std::optional<int> expectedQuantity = std::nullopt,
        std::optional<AmmunitionIssuance> issuance = std::nullopt);
    std::vector<StockMovement> listByProduct(int productId);
    std::vector<StockMovement> listRecent();
    std::vector<InventoryBatch> listBatches(int productId = 0);

private:
    IStockMovementRepository& m_repository;
};
