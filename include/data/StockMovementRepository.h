#pragma once

#include "data/IStockMovementRepository.h"

class DatabaseConnection;

class StockMovementRepository : public IStockMovementRepository
{
public:
    explicit StockMovementRepository(DatabaseConnection& db);

    StockMovement recordMovement(
        int productId, MovementType type, int quantity,
        const std::string& referenceNumber, const std::string& notes,
        const StockBatchDetails& batch,
        const std::optional<int>& expectedQuantity = std::nullopt,
        const std::optional<AmmunitionIssuance>& issuance =
            std::nullopt) override;
    std::vector<StockMovement> getByProduct(int productId) override;
    std::vector<StockMovement> getRecent() override;
    std::vector<InventoryBatch> getBatches(int productId) override;

private:
    DatabaseConnection& m_db;
};
