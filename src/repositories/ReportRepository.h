#pragma once

#include <string>
#include <vector>

#include "../db/Database.h"

struct DailyTotal {
    std::string date;
    long long cents = 0;
    long long count = 0;
};

struct SalesTotals {
    long long cents = 0;
    long long count = 0;
    long long units = 0;
};

struct TopProduct {
    long long productId = 0;
    std::string name, sku;
    long long quantity = 0, revenueCents = 0;
};

struct GroupTotal {
    std::string label;
    long long count = 0, cents = 0;
};

struct ItemSold {
    std::string kind, name;  // kind: product / service / rental
    long long quantity = 0, cents = 0;
};

struct CategoryStock {
    std::string name;
    long long products = 0, units = 0, costCents = 0, retailCents = 0;
};

struct InventoryTotals {
    long long products = 0, inStockProducts = 0, units = 0, low = 0, out = 0;
    long long costCents = 0, retailCents = 0;
};

struct LowStockRow {
    long long id = 0;
    std::string name, sku, unit;
    long long quantity = 0, minStock = 0;
};

// Read-only aggregate queries used by the dashboard, reports and exports.
// Voided sales never count towards any figure here.
class ReportRepository {
public:
    explicit ReportRepository(Database& db) : db_(db) {}

    std::vector<DailyTotal> dailyTotals(const std::string& from, const std::string& to);
    SalesTotals totals(const std::string& from, const std::string& to);
    std::vector<TopProduct> topProducts(const std::string& from, const std::string& to, int limit);
    std::vector<GroupTotal> byPaymentMethod(const std::string& from, const std::string& to);
    std::vector<GroupTotal> byStaff(const std::string& from, const std::string& to);

    // Money received minus refunds on one date, per payment method.
    std::vector<GroupTotal> collected(const std::string& date);
    // Products, services and rentals of that date's completed transactions. Member-owned gear is not a sale.
    std::vector<ItemSold> itemsSold(const std::string& date);

    InventoryTotals inventoryTotals();
    std::vector<CategoryStock> categoryStock();
    std::vector<LowStockRow> lowStock(int limit);

private:
    Database& db_;
};
