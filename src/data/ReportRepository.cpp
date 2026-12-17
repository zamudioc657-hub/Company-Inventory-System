#include "data/ReportRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>
#include <utility>
#include <variant>

#include "data/DatabaseConnection.h"

namespace
{
    // SQL text is built only from the constants below; every user-supplied
    // value is bound as a parameter.
    struct Query
    {
        std::vector<ReportColumn> columns;
        std::string select;   // one expression per column, in order
        std::string from;
        std::vector<std::string> conditions;
        std::string orderBy;  // must end in a unique key for stable paging
        // Label and aggregate expression, computed over all matching rows.
        std::vector<std::pair<std::string, std::string>> totals;

        // One per placeholder, in the order the placeholders appear in
        // "from" followed by "conditions".
        std::vector<std::variant<std::string, int>> params;

        std::string where() const
        {
            std::string out;
            for (const std::string& condition : conditions)
                out += (out.empty() ? " WHERE " : " AND ") + condition;
            return out;
        }

        // Returns the next free parameter index.
        int bind(sql::PreparedStatement& statement) const
        {
            int index = 1;
            for (const auto& param : params)
            {
                if (const int* id = std::get_if<int>(&param))
                    statement.setInt(index++, *id);
                else
                    statement.setString(index++, std::get<std::string>(param));
            }
            return index;
        }
    };

    void addDateFilters(Query& query, const ReportFilter& filter,
                        const std::string& column)
    {
        if (!filter.dateFrom.empty())
        {
            query.conditions.push_back(column + " >= ?");
            query.params.push_back(filter.dateFrom);
        }
        if (!filter.dateTo.empty())
        {
            query.conditions.push_back(column + " < ? + INTERVAL 1 DAY");
            query.params.push_back(filter.dateTo);
        }
    }

    // For queries that have the products table aliased as p.
    void addProductFilters(Query& query, const ReportFilter& filter)
    {
        if (filter.productId > 0)
        {
            query.conditions.push_back("p.product_id = ?");
            query.params.push_back(filter.productId);
        }
        if (filter.categoryId > 0)
        {
            query.conditions.push_back("p.category_id = ?");
            query.params.push_back(filter.categoryId);
        }
        if (filter.supplierId > 0)
        {
            query.conditions.push_back("p.supplier_id = ?");
            query.params.push_back(filter.supplierId);
        }
    }

    constexpr const char* kProductJoins =
        " LEFT JOIN categories c ON c.category_id = p.category_id"
        " LEFT JOIN suppliers s ON s.supplier_id = p.supplier_id";

    constexpr const char* kProductStatus =
        "IF(p.is_active, 'Active', 'Inactive')";

    Query productQuery(ReportType type, const ReportFilter& filter)
    {
        Query query;
        query.from = std::string(" FROM products p") + kProductJoins;
        query.orderBy = "p.product_name, p.product_id";

        if (type == ReportType::Inventory)
        {
            query.columns = {{"SKU"}, {"Product"}, {"Category"}, {"Supplier"},
                             {"Quantity", true}, {"Unit"},
                             {"Reorder level", true}, {"Unit price", true},
                             {"Stock value", true}, {"Status"}};
            query.select =
                std::string("p.sku, p.product_name, c.category_name, "
                            "s.supplier_name, p.quantity, p.unit, "
                            "p.reorder_level, p.unit_price, "
                            "CAST(p.unit_price * p.quantity AS DECIMAL(38,2)), ") +
                kProductStatus;
        }
        else if (type == ReportType::LowStock)
        {
            query.columns = {{"SKU"}, {"Product"}, {"Category"}, {"Supplier"},
                             {"Quantity", true}, {"Unit"},
                             {"Reorder level", true}, {"Shortfall", true}};
            query.select =
                "p.sku, p.product_name, c.category_name, s.supplier_name, "
                "p.quantity, p.unit, p.reorder_level, "
                "p.reorder_level - p.quantity";
            // Same definition of "low stock" as the dashboard.
            query.conditions = {"p.is_active", "p.quantity <= p.reorder_level"};
            query.orderBy =
                "(p.quantity - p.reorder_level), p.product_name, p.product_id";
        }
        else
        {
            query.columns = {{"SKU"}, {"Product"}, {"Description"},
                             {"Category"}, {"Supplier"}, {"Unit"},
                             {"Unit price", true}, {"Status"}, {"Added"}};
            query.select =
                std::string("p.sku, p.product_name, p.description, "
                            "c.category_name, s.supplier_name, p.unit, "
                            "p.unit_price, ") +
                kProductStatus + ", DATE_FORMAT(p.created_at, '%Y-%m-%d')";
        }

        addDateFilters(query, filter, "p.created_at");
        addProductFilters(query, filter);
        return query;
    }

    Query movementQuery(ReportType type, const ReportFilter& filter)
    {
        Query query;
        query.from =
            std::string(" FROM stock_movements m"
                        " JOIN products p ON p.product_id = m.product_id") +
            kProductJoins;
        query.orderBy = "m.created_at DESC, m.movement_id DESC";

        const bool allTypes = type == ReportType::StockMovement;
        query.columns = {{"Date"}, {"SKU"}, {"Product"}, {"Category"},
                         {"Supplier"}};
        query.select =
            "DATE_FORMAT(m.created_at, '%Y-%m-%d %H:%i:%s'), p.sku, "
            "p.product_name, c.category_name, s.supplier_name, ";
        if (allTypes)
        {
            query.columns.push_back({"Type"});
            query.columns.push_back({"Stock change", true});
            query.select +=
                "m.movement_type, CAST(m.quantity_change AS SIGNED), ";
        }
        else if (type == ReportType::Adjustment)
        {
            query.columns.push_back({"Stock change", true});
            query.columns.push_back({"Value change", true});
            query.select +=
                "CAST(m.quantity_change AS SIGNED), "
                "CAST(m.quantity_change * p.unit_price AS DECIMAL(38,2)), ";
            query.conditions.push_back("m.movement_type = 'ADJUSTMENT'");
            query.totals = {
                {"Adjustments", "COUNT(*)"},
                {"Net units",
                 "CAST(COALESCE(SUM(m.quantity_change), 0) AS SIGNED)"},
                {"Net value",
                 "CAST(COALESCE(SUM(m.quantity_change * p.unit_price), 0) "
                 "AS DECIMAL(38,2))"}};
        }
        else
        {
            query.columns.push_back({"Quantity", true});
            query.select += "CAST(ABS(m.quantity_change) AS SIGNED), ";
            query.conditions.push_back(type == ReportType::StockIn
                                           ? "m.movement_type = 'IN'"
                                           : "m.movement_type = 'OUT'");
        }
        query.columns.push_back({"Reference"});
        query.columns.push_back({"Notes"});
        query.select += "m.reference_no, m.notes";
        query.columns.push_back({"User ID", true});
        // Movements posted by completing a staff stock count are attributed
        // to the assignee.
        query.select +=
            ", COALESCE((SELECT a.actor_user_id FROM audit_logs a "
            "WHERE a.action_name = 'inventory.movement' "
            "AND a.entity_type = 'stock_movement' "
            "AND a.entity_id = CAST(m.movement_id AS CHAR) "
            "ORDER BY a.audit_id DESC LIMIT 1), "
            "(SELECT ra.assigned_to FROM record_assignments ra "
            "WHERE ra.movement_id = m.movement_id LIMIT 1))";

        addDateFilters(query, filter, "m.created_at");
        addProductFilters(query, filter);
        if (filter.userId > 0)
        {
            query.conditions.push_back(
                "(EXISTS (SELECT 1 FROM audit_logs a "
                "WHERE a.action_name = 'inventory.movement' "
                "AND a.entity_type = 'stock_movement' "
                "AND a.entity_id = CAST(m.movement_id AS CHAR) "
                "AND a.actor_user_id = ?) "
                "OR EXISTS (SELECT 1 FROM record_assignments ra "
                "WHERE ra.movement_id = m.movement_id "
                "AND ra.assigned_to = ?))");
            query.params.push_back(filter.userId);
            query.params.push_back(filter.userId);
        }
        if (!filter.movementType.empty())
        {
            query.conditions.push_back("m.movement_type = ?");
            query.params.push_back(filter.movementType);
        }
        if (!filter.reference.empty())
        {
            // INSTR rather than LIKE, so % and _ are matched literally.
            query.conditions.push_back("INSTR(m.reference_no, ?) > 0");
            query.params.push_back(filter.reference);
        }
        return query;
    }

    Query supplierQuery(const ReportFilter& filter)
    {
        Query query;
        query.columns = {{"Supplier"}, {"Contact"}, {"Email"}, {"Phone"},
                         {"Address"}, {"Products", true}, {"Status"},
                         {"Added"}};
        query.select =
            "s.supplier_name, s.contact_name, s.email, s.phone, s.address, "
            "(SELECT COUNT(*) FROM products x "
            "WHERE x.supplier_id = s.supplier_id), "
            "IF(s.is_active, 'Active', 'Inactive'), "
            "DATE_FORMAT(s.created_at, '%Y-%m-%d')";
        query.from = " FROM suppliers s";
        query.orderBy = "s.supplier_name, s.supplier_id";

        addDateFilters(query, filter, "s.created_at");
        if (filter.supplierId > 0)
        {
            query.conditions.push_back("s.supplier_id = ?");
            query.params.push_back(filter.supplierId);
        }

        // Product and category filters select the suppliers of matching
        // products.
        std::string match;
        if (filter.productId > 0)
        {
            match += " AND p.product_id = ?";
            query.params.push_back(filter.productId);
        }
        if (filter.categoryId > 0)
        {
            match += " AND p.category_id = ?";
            query.params.push_back(filter.categoryId);
        }
        if (!match.empty())
            query.conditions.push_back(
                "EXISTS (SELECT 1 FROM products p "
                "WHERE p.supplier_id = s.supplier_id" + match + ")");
        return query;
    }

    constexpr const char* kStockValue =
        "CAST(p.unit_price * p.quantity AS DECIMAL(38,2))";

    // Current stock snapshots: valuation and out of stock.
    Query stockLevelQuery(ReportType type, const ReportFilter& filter)
    {
        Query query;
        query.from = std::string(" FROM products p") + kProductJoins;

        if (type == ReportType::Valuation)
        {
            query.columns = {{"SKU"}, {"Product"}, {"Category"}, {"Supplier"},
                             {"Quantity", true}, {"Unit"},
                             {"Unit price", true}, {"Stock value", true},
                             {"Status"}};
            query.select =
                std::string("p.sku, p.product_name, c.category_name, "
                            "s.supplier_name, p.quantity, p.unit, "
                            "p.unit_price, ") +
                kStockValue + ", " + kProductStatus;
            // Inactive products still count while they hold stock.
            query.conditions = {"p.quantity > 0"};
            query.orderBy =
                "(p.unit_price * p.quantity) DESC, p.product_name, "
                "p.product_id";
            query.totals = {
                {"Products", "COUNT(*)"},
                {"Units", "CAST(COALESCE(SUM(p.quantity), 0) AS SIGNED)"},
                {"Total stock value",
                 "CAST(COALESCE(SUM(p.unit_price * p.quantity), 0) "
                 "AS DECIMAL(38,2))"}};
        }
        else
        {
            query.columns = {{"SKU"}, {"Product"}, {"Category"}, {"Supplier"},
                             {"Unit"}, {"Reorder level", true},
                             {"Last stock out"}};
            query.select =
                "p.sku, p.product_name, c.category_name, s.supplier_name, "
                "p.unit, p.reorder_level, "
                "(SELECT DATE_FORMAT(MAX(m.created_at), '%Y-%m-%d') "
                "FROM stock_movements m WHERE m.product_id = p.product_id "
                "AND m.movement_type = 'OUT')";
            query.conditions = {"p.is_active", "p.quantity = 0"};
            query.orderBy = "p.product_name, p.product_id";
        }

        addDateFilters(query, filter, "p.created_at");
        addProductFilters(query, filter);
        return query;
    }

    // Movement totals per category over the filtered period.
    Query movementSummaryQuery(const ReportFilter& filter)
    {
        Query inner;
        addDateFilters(inner, filter, "m.created_at");
        addProductFilters(inner, filter);

        Query query;
        query.columns = {{"Category"}, {"Products moved", true},
                         {"Movements", true}, {"Incoming", true},
                         {"Outgoing", true}, {"Adjustments", true},
                         {"Net change", true}};
        query.select =
            "r.category_name, r.products, r.movements, r.incoming, "
            "r.outgoing, r.adjusted, r.net";
        query.from =
            " FROM (SELECT p.category_id, "
            "COALESCE(c.category_name, 'Uncategorized') AS category_name, "
            "COUNT(DISTINCT m.product_id) AS products, "
            "COUNT(*) AS movements, "
            "CAST(SUM(IF(m.movement_type = 'IN', m.quantity_change, 0)) "
            "AS SIGNED) AS incoming, "
            "CAST(-SUM(IF(m.movement_type = 'OUT', m.quantity_change, 0)) "
            "AS SIGNED) AS outgoing, "
            "CAST(SUM(IF(m.movement_type = 'ADJUSTMENT', m.quantity_change, "
            "0)) AS SIGNED) AS adjusted, "
            "CAST(SUM(m.quantity_change) AS SIGNED) AS net "
            "FROM stock_movements m "
            "JOIN products p ON p.product_id = m.product_id "
            "LEFT JOIN categories c ON c.category_id = p.category_id" +
            inner.where() +
            " GROUP BY p.category_id, c.category_name) r";
        query.orderBy = "r.category_name, r.category_id";
        query.params = std::move(inner.params);
        return query;
    }

    Query productPerformanceQuery(const ReportFilter& filter)
    {
        // The period restricts the joined movements, not the products, so
        // that products without any movement are listed too.
        Query period;
        addDateFilters(period, filter, "m.created_at");
        std::string join;
        for (const std::string& condition : period.conditions)
            join += " AND " + condition;

        Query products;
        addProductFilters(products, filter);

        Query query;
        query.columns = {{"SKU"}, {"Product"}, {"Category"}, {"Supplier"},
                         {"Units issued", true}, {"Issues", true},
                         {"Issued value", true}, {"Units received", true},
                         {"On hand", true}, {"Last issued"}};
        query.select =
            "r.sku, r.product_name, r.category_name, r.supplier_name, "
            "r.issued, r.issues, r.issued_value, r.received, r.quantity, "
            "r.last_issued";
        query.from =
            std::string(
                " FROM (SELECT p.product_id, p.sku, p.product_name, "
                "c.category_name, s.supplier_name, p.quantity, p.is_active, "
                "COUNT(m.movement_id) AS movements, "
                "CAST(-COALESCE(SUM(IF(m.movement_type = 'OUT', "
                "m.quantity_change, 0)), 0) AS SIGNED) AS issued, "
                "COUNT(IF(m.movement_type = 'OUT', 1, NULL)) AS issues, "
                "CAST(-COALESCE(SUM(IF(m.movement_type = 'OUT', "
                "m.quantity_change, 0)), 0) * p.unit_price "
                "AS DECIMAL(38,2)) AS issued_value, "
                "CAST(COALESCE(SUM(IF(m.movement_type = 'IN', "
                "m.quantity_change, 0)), 0) AS SIGNED) AS received, "
                "DATE_FORMAT(MAX(IF(m.movement_type = 'OUT', m.created_at, "
                "NULL)), '%Y-%m-%d') AS last_issued "
                "FROM products p") +
            kProductJoins +
            " LEFT JOIN stock_movements m ON m.product_id = p.product_id" +
            join + products.where() + " GROUP BY p.product_id) r";
        query.conditions = {"(r.is_active OR r.movements > 0)"};
        query.orderBy = "r.issued DESC, r.product_name, r.product_id";
        query.params = std::move(period.params);
        query.params.insert(query.params.end(), products.params.begin(),
                            products.params.end());
        return query;
    }

    // Based on purchase orders; the dates select orders by creation date.
    Query supplierPerformanceQuery(const ReportFilter& filter)
    {
        Query inner;
        addDateFilters(inner, filter, "o.created_at");
        if (filter.productId > 0)
        {
            inner.conditions.push_back("p.product_id = ?");
            inner.params.push_back(filter.productId);
        }
        if (filter.categoryId > 0)
        {
            inner.conditions.push_back("p.category_id = ?");
            inner.params.push_back(filter.categoryId);
        }
        // The supplier the order was placed with, not the product's current one.
        if (filter.supplierId > 0)
        {
            inner.conditions.push_back("o.supplier_id = ?");
            inner.params.push_back(filter.supplierId);
        }

        Query query;
        query.columns = {{"Supplier"}, {"Orders", true}, {"Open", true},
                         {"Received", true}, {"Cancelled", true},
                         {"Units ordered", true}, {"Units received", true},
                         {"Received % of closed", true},
                         {"Avg days to receive", true}};
        query.select =
            "r.supplier_name, r.orders, r.open_orders, r.received, "
            "r.cancelled, r.units_ordered, r.units_received, "
            "CAST(100 * r.received / NULLIF(r.received + r.cancelled, 0) "
            "AS DECIMAL(5,1)), r.days";
        // One row per order first, so multi-line orders are counted once.
        query.from =
            " FROM (SELECT s.supplier_id, s.supplier_name, "
            "COUNT(*) AS orders, "
            "CAST(SUM(t.status IN ('pending', 'approved')) AS SIGNED) "
            "AS open_orders, "
            "CAST(SUM(t.status = 'received') AS SIGNED) AS received, "
            "CAST(SUM(t.status = 'cancelled') AS SIGNED) AS cancelled, "
            "CAST(SUM(IF(t.status = 'cancelled', 0, t.units)) AS SIGNED) "
            "AS units_ordered, "
            "CAST(SUM(IF(t.status = 'received', t.units, 0)) AS SIGNED) "
            "AS units_received, "
            "CAST(AVG(TIMESTAMPDIFF(SECOND, t.created_at, t.received_at)) "
            "/ 86400 AS DECIMAL(10,1)) AS days "
            "FROM (SELECT o.purchase_order_id, o.supplier_id, o.status, "
            "o.created_at, SUM(i.requested_quantity) AS units, "
            "(SELECT MIN(h.changed_at) FROM purchase_order_status_history h "
            "WHERE h.purchase_order_id = o.purchase_order_id "
            "AND h.status = 'received') AS received_at "
            "FROM purchase_orders o "
            "JOIN purchase_order_items i "
            "ON i.purchase_order_id = o.purchase_order_id "
            "JOIN products p ON p.product_id = i.product_id" +
            inner.where() +
            " GROUP BY o.purchase_order_id) t "
            "JOIN suppliers s ON s.supplier_id = t.supplier_id "
            "GROUP BY s.supplier_id) r";
        query.orderBy = "r.supplier_name, r.supplier_id";
        query.params = std::move(inner.params);
        return query;
    }

    // Completed stock counts that did not match the expected quantity.
    Query discrepancyQuery(const ReportFilter& filter)
    {
        Query query;
        query.columns = {{"Counted on"}, {"Count ref"}, {"SKU"}, {"Product"},
                         {"Category"}, {"Expected", true}, {"Counted", true},
                         {"Variance", true}, {"Variance value", true},
                         {"Approval"}, {"User ID", true}};
        query.select =
            "DATE_FORMAT(a.completed_at, '%Y-%m-%d %H:%i:%s'), "
            "a.stock_count_ref, p.sku, p.product_name, c.category_name, "
            "a.expected_quantity, a.actual_quantity, a.variance, "
            "CAST(a.variance * p.unit_price AS DECIMAL(38,2)), "
            "CASE a.approval_status WHEN 'PENDING' THEN 'Pending' "
            "WHEN 'APPROVED' THEN 'Approved' "
            "WHEN 'REJECTED' THEN 'Rejected' ELSE 'Not required' END, "
            "a.assigned_to";
        query.from =
            std::string(" FROM record_assignments a"
                        " JOIN products p ON p.product_id = a.product_id") +
            kProductJoins;
        query.conditions = {"a.assignment_type = 'STOCK_COUNT'",
                            "a.assignment_status = 'COMPLETED'",
                            "a.variance <> 0"};
        query.orderBy = "a.completed_at DESC, a.assignment_id DESC";
        query.totals = {
            {"Discrepancies", "COUNT(*)"},
            {"Net variance",
             "CAST(COALESCE(SUM(a.variance), 0) AS SIGNED)"},
            {"Net variance value",
             "CAST(COALESCE(SUM(a.variance * p.unit_price), 0) "
             "AS DECIMAL(38,2))"}};

        addDateFilters(query, filter, "a.completed_at");
        addProductFilters(query, filter);
        return query;
    }

    // One row per period and product: stock at the start and end of the
    // period and what happened in between. Stock is worked backwards from the
    // current quantity, which only movements change after a product is added.
    // "periods" yields period_start and the exclusive period_end.
    std::string ledgerSql(const std::string& periods,
                          const std::string& productWhere)
    {
        const std::string base =
            "SELECT d.period_start, p.product_id, p.sku, p.product_name, "
            "c.category_name, p.unit, p.unit_price, p.is_active, "
            "p.created_at < d.period_start AS existed, "
            "p.quantity - COALESCE(SUM(IF(m.created_at >= d.period_end, "
            "m.quantity_change, 0)), 0) AS closing, "
            "COALESCE(SUM(IF(m.created_at < d.period_end "
            "AND m.movement_type = 'IN', m.quantity_change, 0)), 0) "
            "AS incoming, "
            "-COALESCE(SUM(IF(m.created_at < d.period_end "
            "AND m.movement_type = 'OUT', m.quantity_change, 0)), 0) "
            "AS outgoing, "
            "COALESCE(SUM(IF(m.created_at < d.period_end "
            "AND m.movement_type = 'ADJUSTMENT', m.quantity_change, 0)), 0) "
            "AS adjusted "
            "FROM (" + periods + ") d "
            "JOIN products p ON p.created_at < d.period_end "
            "LEFT JOIN categories c ON c.category_id = p.category_id "
            "LEFT JOIN stock_movements m ON m.product_id = p.product_id "
            "AND m.created_at >= d.period_start" +
            productWhere + " GROUP BY d.period_start, p.product_id";

        // A product added during the period opens at zero; the quantity it
        // was created with is reported as "added", as it has no movement.
        return "SELECT b.period_start, b.product_id, b.sku, b.product_name, "
               "b.category_name, b.unit, b.unit_price, b.is_active, "
               "CAST(IF(b.existed, b.closing - b.incoming + b.outgoing "
               "- b.adjusted, 0) AS SIGNED) AS opening, "
               "CAST(IF(b.existed, 0, b.closing - b.incoming + b.outgoing "
               "- b.adjusted) AS SIGNED) AS added, "
               "CAST(b.incoming AS SIGNED) AS incoming, "
               "CAST(b.outgoing AS SIGNED) AS outgoing, "
               "CAST(b.adjusted AS SIGNED) AS adjusted, "
               "CAST(b.closing AS SIGNED) AS closing FROM (" + base + ") b";
    }

    Query reconciliationQuery(const ReportFilter& filter)
    {
        Query products;
        addProductFilters(products, filter);

        Query query;
        query.columns = {{"SKU"}, {"Product"}, {"Category"}, {"Unit"},
                         {"Opening", true}, {"New products", true},
                         {"Incoming", true}, {"Outgoing", true},
                         {"Adjustments", true}, {"Closing", true},
                         {"Closing value", true}};
        query.select =
            "r.sku, r.product_name, r.category_name, r.unit, r.opening, "
            "r.added, r.incoming, r.outgoing, r.adjusted, r.closing, "
            "CAST(r.closing * r.unit_price AS DECIMAL(38,2))";

        std::string start = "'1000-01-01'";
        std::string end = "'9999-12-31'";
        if (!filter.dateFrom.empty())
        {
            start = "CAST(? AS DATE)";
            query.params.push_back(filter.dateFrom);
        }
        if (!filter.dateTo.empty())
        {
            end = "CAST(? AS DATE) + INTERVAL 1 DAY";
            query.params.push_back(filter.dateTo);
        }
        query.from =
            " FROM (" +
            ledgerSql("SELECT " + start + " AS period_start, " + end +
                          " AS period_end",
                      products.where()) +
            ") r";
        query.params.insert(query.params.end(), products.params.begin(),
                            products.params.end());
        query.conditions = {
            "(r.is_active OR r.opening <> 0 OR r.added <> 0 "
            "OR r.incoming <> 0 OR r.outgoing <> 0 OR r.adjusted <> 0 "
            "OR r.closing <> 0)"};
        query.orderBy = "r.product_name, r.product_id";

        const auto sum = [](const std::string& column)
        {
            return "CAST(COALESCE(SUM(r." + column + "), 0) AS SIGNED)";
        };
        query.totals = {
            {"Opening stock", sum("opening")},
            {"New products", sum("added")},
            {"Incoming", sum("incoming")},
            {"Outgoing", sum("outgoing")},
            {"Adjustments", sum("adjusted")},
            {"Closing stock", sum("closing")},
            {"Closing value",
             "CAST(COALESCE(SUM(r.closing * r.unit_price), 0) "
             "AS DECIMAL(38,2))"}};
        return query;
    }

    // The same figures as the reconciliation, totalled for each calendar month
    // that overlaps the dates. Without a "From" date, the last 12 months.
    Query monthlyComparisonQuery(const ReportFilter& filter)
    {
        Query products;
        addProductFilters(products, filter);

        Query query;
        query.columns = {{"Month"}, {"Opening", true}, {"New products", true},
                         {"Incoming", true}, {"Outgoing", true},
                         {"Adjustments", true}, {"Closing", true},
                         {"Net change", true}, {"Closing value", true}};
        query.select =
            "r.month, r.opening, r.added, r.incoming, r.outgoing, "
            "r.adjusted, r.closing, r.closing - r.opening, r.closing_value";

        // Parameters are pushed in the order their placeholders appear below:
        // "From", "To", then "From" again.
        std::string first = "b.last_month - INTERVAL 11 MONTH";
        if (!filter.dateFrom.empty())
        {
            first = "CAST(DATE_FORMAT(CAST(? AS DATE), '%Y-%m-01') AS DATE)";
            query.params.push_back(filter.dateFrom);
        }
        std::string last = "CURDATE()";
        if (!filter.dateTo.empty())
        {
            last = "LEAST(CAST(? AS DATE), CURDATE())";
            query.params.push_back(filter.dateTo);
        }
        if (!filter.dateFrom.empty())
            query.params.push_back(filter.dateFrom);

        // Starting no earlier than the first product also keeps the recursion
        // well inside the server's iteration limit.
        const std::string months =
            "WITH RECURSIVE months (period_start, last_month) AS ("
            "SELECT GREATEST(" + first + ", b.first_month), b.last_month "
            "FROM (SELECT CAST(DATE_FORMAT(" + last + ", '%Y-%m-01') AS DATE) "
            "AS last_month, (SELECT CAST(DATE_FORMAT(MIN(created_at), "
            "'%Y-%m-01') AS DATE) FROM products) AS first_month) b "
            "WHERE GREATEST(" + first + ", b.first_month) <= b.last_month "
            "UNION ALL "
            "SELECT period_start + INTERVAL 1 MONTH, last_month FROM months "
            "WHERE period_start < last_month) "
            "SELECT period_start, period_start + INTERVAL 1 MONTH "
            "AS period_end FROM months";
        query.from =
            " FROM (SELECT DATE_FORMAT(l.period_start, '%Y-%m') AS month, "
            "CAST(SUM(l.opening) AS SIGNED) AS opening, "
            "CAST(SUM(l.added) AS SIGNED) AS added, "
            "CAST(SUM(l.incoming) AS SIGNED) AS incoming, "
            "CAST(SUM(l.outgoing) AS SIGNED) AS outgoing, "
            "CAST(SUM(l.adjusted) AS SIGNED) AS adjusted, "
            "CAST(SUM(l.closing) AS SIGNED) AS closing, "
            "CAST(SUM(l.closing * l.unit_price) AS DECIMAL(38,2)) "
            "AS closing_value FROM (" +
            ledgerSql(months, products.where()) +
            ") l GROUP BY l.period_start) r";
        query.params.insert(query.params.end(), products.params.begin(),
                            products.params.end());
        query.orderBy = "r.month DESC";
        return query;
    }

    Query buildQuery(ReportType type, const ReportFilter& filter)
    {
        switch (type)
        {
            case ReportType::Inventory:
            case ReportType::LowStock:
            case ReportType::Product:
                return productQuery(type, filter);
            case ReportType::StockIn:
            case ReportType::StockOut:
            case ReportType::StockMovement:
            case ReportType::Adjustment:
                return movementQuery(type, filter);
            case ReportType::Supplier:
                return supplierQuery(filter);
            case ReportType::Valuation:
            case ReportType::OutOfStock:
                return stockLevelQuery(type, filter);
            case ReportType::MovementSummary:
                return movementSummaryQuery(filter);
            case ReportType::ProductPerformance:
                return productPerformanceQuery(filter);
            case ReportType::SupplierPerformance:
                return supplierPerformanceQuery(filter);
            case ReportType::Discrepancy:
                return discrepancyQuery(filter);
            case ReportType::MonthlyComparison:
                return monthlyComparisonQuery(filter);
            case ReportType::Reconciliation:
                return reconciliationQuery(filter);
        }
        throw DatabaseError("Unknown report type.");
    }

    std::string text(sql::ResultSet& result, int column)
    {
        const sql::SQLString value = result.getString(column);
        return result.wasNull() ? std::string() : std::string(value.c_str());
    }

    std::vector<ReportOption> readOptions(sql::Connection& connection,
                                          const char* statementText)
    {
        std::unique_ptr<sql::Statement> statement(connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(
            statement->executeQuery(statementText));
        std::vector<ReportOption> options;
        while (result->next())
            options.push_back({result->getInt(1), text(*result, 2)});
        return options;
    }
}

ReportRepository::ReportRepository(DatabaseConnection& db) : m_db(db) {}

ReportPage ReportRepository::getReport(ReportType type,
                                       const ReportFilter& filter,
                                       int page, int pageSize)
{
    try
    {
        sql::Connection& connection = m_db.get();
        const Query query = buildQuery(type, filter);

        ReportPage report;
        report.columns = query.columns;
        report.page = page;
        report.pageSize = pageSize;

        {
            std::unique_ptr<sql::PreparedStatement> count(
                connection.prepareStatement(
                    "SELECT COUNT(*)" + query.from + query.where()));
            query.bind(*count);
            std::unique_ptr<sql::ResultSet> result(count->executeQuery());
            if (result->next())
                report.totalRows = result->getInt64(1);
        }

        if (!query.totals.empty())
        {
            std::string expressions;
            for (const auto& total : query.totals)
                expressions +=
                    (expressions.empty() ? "" : ", ") + total.second;
            std::unique_ptr<sql::PreparedStatement> totals(
                connection.prepareStatement(
                    "SELECT " + expressions + query.from + query.where()));
            query.bind(*totals);
            std::unique_ptr<sql::ResultSet> result(totals->executeQuery());
            if (result->next())
                for (std::size_t i = 0; i < query.totals.size(); ++i)
                    report.totals.push_back(
                        {query.totals[i].first,
                         text(*result, static_cast<int>(i) + 1)});
        }

        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT " + query.select + query.from + query.where() +
                " ORDER BY " + query.orderBy + " LIMIT ? OFFSET ?"));
        int index = query.bind(*statement);
        statement->setInt(index++, pageSize);
        statement->setInt64(
            index, static_cast<std::int64_t>(page - 1) * pageSize);

        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        const int columnCount = static_cast<int>(query.columns.size());
        while (result->next())
        {
            std::vector<std::string> row;
            row.reserve(query.columns.size());
            for (int column = 1; column <= columnCount; ++column)
                row.push_back(text(*result, column));
            report.rows.push_back(std::move(row));
        }
        return report;
    }
    catch (sql::SQLException& error)
    {
        throw DatabaseError(std::string("Database error: ") + error.what());
    }
}

ReportOptions ReportRepository::getOptions()
{
    try
    {
        sql::Connection& connection = m_db.get();
        ReportOptions options;
        options.products = readOptions(
            connection,
            "SELECT product_id, CONCAT(product_name, ' (', sku, ')') "
            "FROM products ORDER BY product_name, product_id");
        options.categories = readOptions(
            connection,
            "SELECT category_id, category_name FROM categories "
            "ORDER BY category_name");
        options.suppliers = readOptions(
            connection,
            "SELECT supplier_id, supplier_name FROM suppliers "
            "ORDER BY supplier_name");
        return options;
    }
    catch (sql::SQLException& error)
    {
        throw DatabaseError(std::string("Database error: ") + error.what());
    }
}
