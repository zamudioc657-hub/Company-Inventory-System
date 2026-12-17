#pragma once

#include <cstdint>
#include <string>
#include <vector>

enum class ReportType
{
    Inventory,
    LowStock,
    StockIn,
    StockOut,
    StockMovement,
    Supplier,
    Product,
    Valuation,
    OutOfStock,
    MovementSummary,
    ProductPerformance,
    SupplierPerformance,
    Adjustment,
    Discrepancy,
    MonthlyComparison,
    Reconciliation
};

// Empty strings and zero ids mean "no filter".
struct ReportFilter
{
    // Inclusive, "YYYY-MM-DD". Movement reports filter on the movement date;
    // the other reports filter on the date the record was added.
    std::string dateFrom;
    std::string dateTo;
    int productId{};
    int categoryId{};
    int supplierId{};
    // Used by the Transactions page; movement queries only.
    std::string movementType;  // "IN", "OUT" or "ADJUSTMENT"
    std::string reference;     // part of a reference number
    int userId{};              // actor recorded in audit_logs; movement queries only
};

struct ReportColumn
{
    std::string label;
    bool numeric{};
};

// A total over every row matching the filter, not just the current page.
struct ReportTotal
{
    std::string label;
    std::string value;
};

// One page of a report. Cells are already formatted as text.
struct ReportPage
{
    std::vector<ReportColumn> columns;
    std::vector<std::vector<std::string>> rows;
    std::int64_t totalRows{};
    int page{1};
    int pageSize{};
    std::vector<ReportTotal> totals;  // empty for reports without totals
};

struct ReportOption
{
    int id{};
    std::string name;
};

// Choices for the filter lists, including inactive records so that history
// can still be reported on.
struct ReportOptions
{
    std::vector<ReportOption> products;
    std::vector<ReportOption> categories;
    std::vector<ReportOption> suppliers;
};
