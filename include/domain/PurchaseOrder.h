#pragma once

#include <string>
#include <vector>

enum class PurchaseOrderStatus
{
    Pending,
    Approved,
    Received,
    Cancelled
};

struct PurchaseOrderItem
{
    int productId{};
    std::string sku;
    std::string productName;
    int requestedQuantity{};
};

struct PurchaseOrderStatusChange
{
    PurchaseOrderStatus status{PurchaseOrderStatus::Pending};
    std::string changedBy;
    std::string changedAt;
    std::string note;
};

struct PurchaseOrder
{
    int id{};
    int supplierId{};
    std::string supplierName;
    PurchaseOrderStatus status{PurchaseOrderStatus::Pending};
    int createdBy{};
    std::string createdByName;
    std::string createdAt;
    std::string updatedAt;
    std::string notes;
    std::vector<PurchaseOrderItem> items;
    std::vector<PurchaseOrderStatusChange> history;
};
