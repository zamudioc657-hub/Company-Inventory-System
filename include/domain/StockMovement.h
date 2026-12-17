#pragma once

#include <optional>
#include <string>

enum class MovementType
{
    StockIn,
    StockOut,
    Adjustment
};

// Optional ammunition issuance recorded together with a stock-out movement.
// type is "CUSTOMER" or "RANGE_CONSUMPTION".
struct AmmunitionIssuance
{
    std::string type;
    std::optional<int> customerId;
    std::optional<long long> transactionId;
    int issuedBy{};
};

struct StockMovement
{
    int id{};
    int productId{};
    std::string productName;
    std::string sku;
    MovementType type{MovementType::StockIn};
    int quantityChange{};
    std::string referenceNumber;
    std::string notes;
    std::string batchDetails;
    std::string createdAt;
};