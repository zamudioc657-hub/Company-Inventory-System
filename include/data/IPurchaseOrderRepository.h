#pragma once

#include <optional>
#include <map>
#include <vector>

#include "domain/InventoryBatch.h"
#include "domain/PurchaseOrder.h"

class IPurchaseOrderRepository
{
public:
    virtual ~IPurchaseOrderRepository() = default;

    virtual PurchaseOrder create(const PurchaseOrder& order) = 0;
    virtual std::vector<PurchaseOrder> getAll() = 0;
    virtual std::optional<PurchaseOrder> getById(int id) = 0;
    virtual PurchaseOrder approve(int id, int userId) = 0;
    virtual PurchaseOrder receive(
        int id, int userId,
        const std::map<int, StockBatchDetails>& batches) = 0;
    virtual PurchaseOrder cancel(int id, int userId, const std::string& note) = 0;
};
