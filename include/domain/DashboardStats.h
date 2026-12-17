#pragma once

#include <string>
#include <vector>

struct LowStockItem
{
    int id{};
    std::string sku;
    std::string name;
    int quantity{};
    int reorderLevel{};
};

struct RecentProduct
{
    int id{};
    std::string sku;
    std::string name;
    int quantity{};
    std::string createdAt;
};

struct RecentStockMovement
{
    int id{};
    int productId{};
    std::string productName;
    std::string sku;
    std::string type;
    int quantityChange{};
    std::string referenceNumber;
    std::string createdAt;
};

struct MovementSummary
{
    std::string type;
    int count{};
    long long units{};
};

// Figures shown on the dashboard. All values come from the database.
struct DashboardStats
{
    int totalProducts{};
    int activeProducts{};
    // Active products with quantity <= reorder level.
    int lowStockProducts{};
    int totalSuppliers{};
    int totalCategories{};
    int criticalStockProducts{}; // Active products with no stock.
    std::string totalStockValue{"0.00"};
    std::vector<LowStockItem> lowStock; // most urgent first, capped
    std::vector<LowStockItem> criticalStock; // active zero-stock products
    std::vector<RecentProduct> recentlyAddedProducts;
    std::vector<RecentStockMovement> recentMovements;
    std::vector<MovementSummary> movementSummaries;
};
