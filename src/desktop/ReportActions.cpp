#include "desktop/ReportActions.h"

#include <cmath>
#include <limits>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    ReportType parseType(const json::Value& data)
    {
        const std::string name = data.getString("report").value_or("");
        if (name == "inventory") return ReportType::Inventory;
        if (name == "low_stock") return ReportType::LowStock;
        if (name == "stock_in") return ReportType::StockIn;
        if (name == "stock_out") return ReportType::StockOut;
        if (name == "stock_movements") return ReportType::StockMovement;
        if (name == "suppliers") return ReportType::Supplier;
        if (name == "products") return ReportType::Product;
        if (name == "valuation") return ReportType::Valuation;
        if (name == "out_of_stock") return ReportType::OutOfStock;
        if (name == "movement_summary") return ReportType::MovementSummary;
        if (name == "product_performance")
            return ReportType::ProductPerformance;
        if (name == "supplier_performance")
            return ReportType::SupplierPerformance;
        if (name == "adjustments") return ReportType::Adjustment;
        if (name == "discrepancies") return ReportType::Discrepancy;
        if (name == "monthly_comparison") return ReportType::MonthlyComparison;
        if (name == "reconciliation") return ReportType::Reconciliation;
        throw ValidationError("Unknown report.");
    }

    int optionalInt(const json::Value& data, const char* key, int fallback)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return fallback;
        if (value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 0 ||
            value->number > std::numeric_limits<int>::max())
            throw ValidationError(std::string("'") + key +
                                  "' must be a whole number.");
        return static_cast<int>(value->number);
    }

    std::string optionalString(const json::Value& data, const char* key)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return {};
        if (!value->isString())
            throw ValidationError(std::string("'") + key + "' must be text.");
        return value->string;
    }

    // Joins the items into a JSON array.
    template <class Items, class F>
    std::string array(const Items& items, F&& toJson)
    {
        std::string out = "[";
        for (const auto& item : items)
        {
            if (out.size() > 1)
                out += ',';
            out += toJson(item);
        }
        return out + "]";
    }

    ReportFilter parseFilter(const json::Value& data)
    {
        ReportFilter filter;
        filter.dateFrom = optionalString(data, "dateFrom");
        filter.dateTo = optionalString(data, "dateTo");
        filter.productId = optionalInt(data, "productId", 0);
        filter.categoryId = optionalInt(data, "categoryId", 0);
        filter.supplierId = optionalInt(data, "supplierId", 0);
        return filter;
    }

    std::string pageJson(const ReportPage& report)
    {
        const std::string columns = array(
            report.columns, [](const ReportColumn& column)
            {
                return "{\"label\":" + json::quote(column.label) +
                       ",\"numeric\":" +
                       (column.numeric ? "true" : "false") + "}";
            });
        const std::string rows = array(
            report.rows, [](const std::vector<std::string>& row)
            {
                return array(row, [](const std::string& cell)
                             { return json::quote(cell); });
            });

        const std::string totals = array(
            report.totals, [](const ReportTotal& total)
            {
                return "{\"label\":" + json::quote(total.label) +
                       ",\"value\":" + json::quote(total.value) + "}";
            });

        return "{\"columns\":" + columns + ",\"rows\":" + rows +
               ",\"totals\":" + totals +
               ",\"totalRows\":" + std::to_string(report.totalRows) +
               ",\"page\":" + std::to_string(report.page) +
               ",\"pageSize\":" + std::to_string(report.pageSize) + "}";
    }

    std::string optionsJson(const std::vector<ReportOption>& options)
    {
        return array(options, [](const ReportOption& option)
        {
            return "{\"id\":" + std::to_string(option.id) +
                   ",\"name\":" + json::quote(option.name) + "}";
        });
    }
}

void registerReportActions(MessageHandler& handler,
                           ReportServiceProvider provider)
{
    handler.registerAction(
        "get_report",
        [provider](const json::Value& data) -> std::string
        {
            const ReportType type = parseType(data);
            return pageJson(provider().getReport(
                type, parseFilter(data), optionalInt(data, "page", 1),
                optionalInt(data, "pageSize", 50)));
        });

    // The movement history for anyone who may view inventory; it has its own
    // action so that it does not require reports.view.
    handler.registerAction(
        "get_transactions",
        [provider](const json::Value& data) -> std::string
        {
            ReportFilter filter = parseFilter(data);
            filter.movementType = optionalString(data, "type");
            filter.reference = optionalString(data, "reference");
            filter.userId = optionalInt(data, "userId", 0);
            return pageJson(provider().getReport(
                ReportType::StockMovement, filter,
                optionalInt(data, "page", 1),
                optionalInt(data, "pageSize", 50)));
        });

    handler.registerAction(
        "get_report_options",
        [provider](const json::Value&) -> std::string
        {
            const ReportOptions options = provider().getOptions();
            return "{\"products\":" + optionsJson(options.products) +
                   ",\"categories\":" + optionsJson(options.categories) +
                   ",\"suppliers\":" + optionsJson(options.suppliers) + "}";
        });
}
