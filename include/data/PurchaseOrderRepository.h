#pragma once

#include <map>

#include "data/IPurchaseOrderRepository.h"

class DatabaseConnection;

class PurchaseOrderRepository : public IPurchaseOrderRepository
{
public:
    explicit PurchaseOrderRepository(DatabaseConnection& db);

    PurchaseOrder create(const PurchaseOrder& order) override;
    std::vector<PurchaseOrder> getAll() override;
    std::optional<PurchaseOrder> getById(int id) override;
    PurchaseOrder approve(int id, int userId) override;
    PurchaseOrder receive(
        int id, int userId,
        const std::map<int, StockBatchDetails>& batches) override;
    PurchaseOrder cancel(int id, int userId, const std::string& note) override;

private:
    DatabaseConnection& m_db;
};
