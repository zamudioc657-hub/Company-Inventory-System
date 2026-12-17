#include "desktop/StockMovementActions.h"

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include "application/ServiceErrors.h"

namespace
{
    const char* typeName(MovementType type)
    {
        switch (type)
        {
            case MovementType::StockIn: return "IN";
            case MovementType::StockOut: return "OUT";
            case MovementType::Adjustment: return "ADJUSTMENT";
        }
        throw ValidationError("Movement type is invalid.");
    }

    MovementType parseType(const json::Value& data)
    {
        const json::Value* value = data.find("type");
        if (!value || !value->isString())
            throw ValidationError("Movement type is required.");
        if (value->string == "IN") return MovementType::StockIn;
        if (value->string == "OUT") return MovementType::StockOut;
        if (value->string == "ADJUSTMENT") return MovementType::Adjustment;
        throw ValidationError("Movement type must be IN, OUT or ADJUSTMENT.");
    }

    int requiredInt(const json::Value& data, const char* key,
                    const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value)
            throw ValidationError(std::string(label) + " is required.");
        if (value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number <= 0 ||
            value->number > std::numeric_limits<int>::max())
            throw ValidationError(std::string(label) +
                                  " must be a positive whole number.");
        return static_cast<int>(value->number);
    }

    int requiredQuantity(const json::Value& data)
    {
        const json::Value* value = data.find("quantity");
        if (!value)
            throw ValidationError("Quantity is required.");
        if (value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 0 ||
            value->number > std::numeric_limits<int>::max())
            throw ValidationError(
                "Quantity must be a non-negative whole number.");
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

    std::string toJson(const StockMovement& movement)
    {
        return "{\"id\":" + std::to_string(movement.id) +
               ",\"productId\":" + std::to_string(movement.productId) +
               ",\"productName\":" + json::quote(movement.productName) +
               ",\"sku\":" + json::quote(movement.sku) +
               ",\"type\":" + json::quote(typeName(movement.type)) +
               ",\"quantityChange\":" +
               std::to_string(movement.quantityChange) +
               ",\"referenceNumber\":" +
               json::quote(movement.referenceNumber) +
               ",\"notes\":" + json::quote(movement.notes) +
               ",\"batchDetails\":" + json::quote(movement.batchDetails) +
               ",\"createdAt\":" + json::quote(movement.createdAt) + "}";
    }

    std::string toJson(const std::vector<StockMovement>& movements)
    {
        std::string out = "{\"movements\":[";
        bool first = true;
        for (const StockMovement& movement : movements)
        {
            if (!first)
                out += ',';
            first = false;
            out += toJson(movement);
        }
        return out + "]}";
    }

    std::string toJson(const InventoryBatch& batch)
    {
        return "{\"id\":" + std::to_string(batch.id) +
               ",\"productId\":" + std::to_string(batch.productId) +
               ",\"productName\":" + json::quote(batch.productName) +
               ",\"sku\":" + json::quote(batch.sku) +
               ",\"batchNumber\":" +
               json::quote(batch.details.batchNumber) +
               ",\"manufacturingDate\":" +
               json::quote(batch.details.manufacturingDate) +
               ",\"expirationDate\":" +
               json::quote(batch.details.expirationDate) +
               ",\"receivedQuantity\":" +
               std::to_string(batch.receivedQuantity) +
               ",\"remainingQuantity\":" +
               std::to_string(batch.remainingQuantity) +
               ",\"supplierReference\":" +
               json::quote(batch.details.supplierReference) +
               ",\"receivedAt\":" + json::quote(batch.receivedAt) + "}";
    }

    std::string toBatchesJson(const std::vector<InventoryBatch>& batches)
    {
        std::string out = "{\"batches\":[";
        bool first = true;
        for (const InventoryBatch& batch : batches)
        {
            if (!first)
                out += ',';
            first = false;
            out += toJson(batch);
        }
        return out + "]}";
    }
}

void registerStockMovementActions(MessageHandler& handler,
                                  StockMovementServiceProvider provider,
                                  ProductServiceProvider productProvider,
                                  StockMovementUserProvider userProvider)
{
    handler.registerAction(
        "record_stock_movement",
        [provider, productProvider, userProvider](
            const json::Value& data) -> std::string
        {
            const int productId = requiredInt(data, "productId", "Product id");
            const MovementType type = parseType(data);
            int quantity = requiredQuantity(data);
            const std::string quantityUnit =
                optionalString(data, "quantityUnit", "Quantity unit");
            const Product product = productProvider().getProduct(productId);
            if (product.ammunition)
            {
                if (quantityUnit == "packages")
                {
                    const long long converted =
                        static_cast<long long>(quantity) *
                        product.ammunition->unitsPerPackage;
                    if (converted > std::numeric_limits<int>::max())
                        throw ValidationError(
                            "Package quantity exceeds the maximum stock quantity.");
                    quantity = static_cast<int>(converted);
                }
                else if (quantityUnit != "units")
                {
                    throw ValidationError(
                        "Ammunition quantity unit must be units or packages.");
                }
            }
            else if (!quantityUnit.empty() && quantityUnit != "units")
            {
                throw ValidationError(
                    "Packages can only be used for ammunition products.");
            }
            StockBatchDetails batch{
                optionalString(data, "batchNumber", "Batch number"),
                optionalString(data, "manufacturingDate", "Manufacturing date"),
                optionalString(data, "expirationDate", "Expiration date"),
                optionalString(data, "supplierReference", "Supplier reference")};
            if (product.ammunition && type == MovementType::StockIn &&
                batch.batchNumber.find_first_not_of(" \t\r\n") ==
                    std::string::npos)
                throw ValidationError(
                    "A lot number is required when receiving ammunition.");
            // "Set stock count" replaces the quantity, so it must say which
            // quantity the user was looking at.
            std::optional<int> expectedQuantity;
            if (type == MovementType::Adjustment)
            {
                const json::Value* value = data.find("expectedQuantity");
                if (!value || value->type != json::Value::Type::Number ||
                    value->number != std::floor(value->number) ||
                    value->number < 0 ||
                    value->number > std::numeric_limits<int>::max())
                    throw ValidationError(
                        "The current stock quantity is required to set a "
                        "stock count. Refresh and try again.");
                expectedQuantity = static_cast<int>(value->number);
            }
            // Batches are always chosen by the backend (FEFO); the page only
            // says who the ammunition was issued to.
            std::optional<AmmunitionIssuance> issuance;
            const std::string issuanceType =
                optionalString(data, "issuanceType", "Issuance type");
            if (!issuanceType.empty())
            {
                if (!product.ammunition)
                    throw ValidationError(
                        "Only ammunition products can be issued.");
                const std::string token =
                    optionalString(data, "sessionToken", "Session token");
                if (token.empty() || !userProvider)
                    throw ValidationError("Authentication required.");
                AmmunitionIssuance request;
                request.type = issuanceType;
                if (data.find("customerId") &&
                    data.find("customerId")->type != json::Value::Type::Null)
                    request.customerId =
                        requiredInt(data, "customerId", "Customer id");
                if (data.find("transactionId") &&
                    data.find("transactionId")->type != json::Value::Type::Null)
                    request.transactionId =
                        requiredInt(data, "transactionId", "Transaction id");
                request.issuedBy = userProvider(token).id;
                issuance = std::move(request);
            }
            StockMovement movement = provider().recordMovement(
                productId, type, quantity,
                optionalString(data, "referenceNumber", "Reference number"),
                optionalString(data, "notes", "Notes"), std::move(batch),
                expectedQuantity, std::move(issuance));
            return toJson(movement);
        });

    handler.registerAction(
        "get_stock_movements",
        [provider](const json::Value& data) -> std::string
        {
            if (data.find("productId"))
            {
                const int productId =
                    requiredInt(data, "productId", "Product id");
                return toJson(provider().listByProduct(productId));
            }
            return toJson(provider().listRecent());
        });

    handler.registerAction(
        "get_stock_batches",
        [provider](const json::Value& data) -> std::string
        {
            const int productId = data.find("productId")
                ? requiredInt(data, "productId", "Product id")
                : 0;
            return toBatchesJson(provider().listBatches(productId));
        });
}
