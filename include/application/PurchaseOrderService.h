#pragma once

#include <string>
#include <map>
#include <vector>

#include "data/IPurchaseOrderRepository.h"

class PurchaseOrderService
{
public:
    explicit PurchaseOrderService(IPurchaseOrderRepository& repository);

    PurchaseOrder createOrder(int supplierId, int userId,
                              std::vector<PurchaseOrderItem> items,
                              std::string notes);
    std::vector<PurchaseOrder> listOrders();
    PurchaseOrder getOrder(int id);
    PurchaseOrder approveOrder(int id, int userId);
    PurchaseOrder receiveOrder(
        int id, int userId,
        std::map<int, StockBatchDetails> batches = {});
    PurchaseOrder cancelOrder(int id, int userId, std::string note);

private:
    IPurchaseOrderRepository& m_repository;
};
