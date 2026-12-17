#include "desktop/PurchaseOrderActions.h"

#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <utility>

#include "application/ServiceErrors.h"

namespace
{
    const char* statusName(PurchaseOrderStatus status)
    {
        switch (status)
        {
            case PurchaseOrderStatus::Pending: return "pending";
            case PurchaseOrderStatus::Approved: return "approved";
            case PurchaseOrderStatus::Received: return "received";
            case PurchaseOrderStatus::Cancelled: return "cancelled";
        }
        throw ValidationError("Purchase order status is invalid.");
    }

    int requiredInt(const json::Value& data, const char* key,
                    const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number <= 0 ||
            value->number > std::numeric_limits<int>::max())
            throw ValidationError(std::string(label) +
                                  " must be a positive whole number.");
        return static_cast<int>(value->number);
    }

    std::string optionalString(const json::Value& data, const char* key,
                               const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return {};
        if (!value->isString())
            throw ValidationError(std::string(label) + " must be text.");
        return value->string;
    }

    std::map<int, StockBatchDetails> receiveBatches(const json::Value& data)
    {
        std::map<int, StockBatchDetails> batches;
        const json::Value* values = data.find("batches");
        if (!values)
            return batches;
        if (values->type != json::Value::Type::Array)
            throw ValidationError("Batches must be an array.");
        if (values->array.size() > 100)
            throw ValidationError("A purchase order cannot exceed 100 batches.");
        for (const json::Value& value : values->array)
        {
            if (!value.isObject())
                throw ValidationError("Each batch must be an object.");
            const int productId = requiredInt(value, "productId", "Product id");
            StockBatchDetails batch{
                optionalString(value, "batchNumber", "Batch number"),
                optionalString(value, "manufacturingDate", "Manufacturing date"),
                optionalString(value, "expirationDate", "Expiration date"),
                optionalString(value, "supplierReference", "Supplier reference")};
            if (!batches.emplace(productId, std::move(batch)).second)
                throw ValidationError(
                    "A purchase order can only have one batch per product.");
        }
        return batches;
    }

    std::string sessionToken(const json::Value& data)
    {
        const auto token = data.getString("sessionToken");
        if (!token || token->empty())
            throw ValidationError("Authentication required.");
        return *token;
    }

    std::string toJson(const PurchaseOrder& order)
    {
        std::string out =
            "{\"id\":" + std::to_string(order.id) +
            ",\"supplierId\":" + std::to_string(order.supplierId) +
            ",\"supplierName\":" + json::quote(order.supplierName) +
            ",\"status\":" + json::quote(statusName(order.status)) +
            ",\"createdBy\":" + std::to_string(order.createdBy) +
            ",\"createdByName\":" + json::quote(order.createdByName) +
            ",\"createdAt\":" + json::quote(order.createdAt) +
            ",\"updatedAt\":" + json::quote(order.updatedAt) +
            ",\"notes\":" + json::quote(order.notes) +
            ",\"items\":[";
        bool first = true;
        for (const PurchaseOrderItem& item : order.items)
        {
            if (!first)
                out += ',';
            first = false;
            out += "{\"productId\":" + std::to_string(item.productId) +
                   ",\"sku\":" + json::quote(item.sku) +
                   ",\"productName\":" + json::quote(item.productName) +
                   ",\"requestedQuantity\":" +
                   std::to_string(item.requestedQuantity) + "}";
        }
        out += "],\"history\":[";
        first = true;
        for (const PurchaseOrderStatusChange& change : order.history)
        {
            if (!first)
                out += ',';
            first = false;
            out += "{\"status\":" + json::quote(statusName(change.status)) +
                   ",\"changedBy\":" + json::quote(change.changedBy) +
                   ",\"changedAt\":" + json::quote(change.changedAt) +
                   ",\"note\":" + json::quote(change.note) + "}";
        }
        return out + "]}";
    }

    std::string toListJson(const std::vector<PurchaseOrder>& orders)
    {
        std::string out = "{\"purchaseOrders\":[";
        bool first = true;
        for (const PurchaseOrder& order : orders)
        {
            if (!first)
                out += ',';
            first = false;
            out += toJson(order);
        }
        return out + "]}";
    }
}

void registerPurchaseOrderActions(
    MessageHandler& handler, PurchaseOrderServiceProvider serviceProvider,
    PurchaseOrderUserProvider userProvider,
    ProductServiceProvider productProvider)
{
    handler.registerAction(
        "list_purchase_orders",
        [serviceProvider](const json::Value&) -> std::string
        {
            return toListJson(serviceProvider().listOrders());
        });

    handler.registerAction(
        "get_purchase_order",
        [serviceProvider](const json::Value& data) -> std::string
        {
            return toJson(serviceProvider().getOrder(
                requiredInt(data, "id", "Purchase order id")));
        });

    handler.registerAction(
        "create_purchase_order",
        [serviceProvider, userProvider, productProvider](
            const json::Value& data) -> std::string
        {
            const json::Value* values = data.find("items");
            if (!values || values->type != json::Value::Type::Array)
                throw ValidationError("Purchase order items are required.");
            if (values->array.size() > 100)
                throw ValidationError("A purchase order cannot exceed 100 items.");
            std::vector<PurchaseOrderItem> items;
            items.reserve(values->array.size());
            for (const json::Value& value : values->array)
            {
                if (!value.isObject())
                    throw ValidationError("Each purchase order item must be an object.");
                PurchaseOrderItem item;
                item.productId = requiredInt(value, "productId", "Product id");
                item.requestedQuantity =
                    requiredInt(value, "requestedQuantity", "Requested quantity");
                const std::string quantityUnit =
                    optionalString(value, "quantityUnit", "Quantity unit");
                if (quantityUnit == "packages")
                {
                    if (!productProvider)
                        throw ValidationError(
                            "Package conversion is unavailable.");
                    const Product product =
                        productProvider().getProduct(item.productId);
                    if (!product.ammunition)
                        throw ValidationError(
                            "Packages can only be used for ammunition products.");
                    const long long converted =
                        static_cast<long long>(item.requestedQuantity) *
                        product.ammunition->unitsPerPackage;
                    if (converted > std::numeric_limits<int>::max())
                        throw ValidationError(
                            "Package quantity exceeds the maximum stock quantity.");
                    item.requestedQuantity = static_cast<int>(converted);
                }
                else if (!quantityUnit.empty() && quantityUnit != "units")
                {
                    throw ValidationError(
                        "Quantity unit must be units or packages.");
                }
                items.push_back(std::move(item));
            }
            const User user = userProvider(sessionToken(data));
            return toJson(serviceProvider().createOrder(
                requiredInt(data, "supplierId", "Supplier id"), user.id,
                std::move(items), optionalString(data, "notes", "Notes")));
        });

    handler.registerAction(
        "approve_purchase_order",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            const User user = userProvider(sessionToken(data));
            return toJson(serviceProvider().approveOrder(
                requiredInt(data, "id", "Purchase order id"), user.id));
        });

    handler.registerAction(
        "receive_purchase_order",
        [serviceProvider, userProvider, productProvider](
            const json::Value& data) -> std::string
        {
            const User user = userProvider(sessionToken(data));
            const int orderId =
                requiredInt(data, "id", "Purchase order id");
            const std::map<int, StockBatchDetails> batches =
                receiveBatches(data);
            if (productProvider)
            {
                for (const PurchaseOrderItem& item :
                     serviceProvider().getOrder(orderId).items)
                {
                    const Product product =
                        productProvider().getProduct(item.productId);
                    const auto batch = batches.find(item.productId);
                    if (product.ammunition &&
                        (batch == batches.end() ||
                         batch->second.batchNumber.find_first_not_of(
                             " \t\r\n") == std::string::npos))
                        throw ValidationError(
                            "A lot number is required when receiving ammunition.");
                }
            }
            return toJson(serviceProvider().receiveOrder(
                orderId, user.id, batches));
        });

    handler.registerAction(
        "cancel_purchase_order",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            const User user = userProvider(sessionToken(data));
            return toJson(serviceProvider().cancelOrder(
                requiredInt(data, "id", "Purchase order id"), user.id,
                optionalString(data, "note", "Cancellation note")));
        });
}
