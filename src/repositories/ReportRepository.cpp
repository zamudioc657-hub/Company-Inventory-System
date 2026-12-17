#include "ReportRepository.h"

#include "../core/Util.h"

namespace {

// shared "completed sales in [from, to]" condition, params appended in order
std::string periodClause(const std::string& from, const std::string& to, Params& p, const char* alias = "s") {
    std::string a = alias;
    p.push_back(from + " 00:00:00");
    p.push_back(util::addDays(to, 1) + " 00:00:00");
    return " WHERE " + a + ".status = 'completed' AND " + a + ".created_at >= ? AND " + a + ".created_at < ? ";
}

}  // namespace

std::vector<DailyTotal> ReportRepository::dailyTotals(const std::string& from, const std::string& to) {
    Params p;
    std::string sql = "SELECT SUBSTR(s.created_at, 1, 10) AS d, SUM(s.total_amount) AS total, COUNT(*) AS n FROM sales s" +
                      periodClause(from, to, p) + "GROUP BY SUBSTR(s.created_at, 1, 10) ORDER BY d";
    std::vector<DailyTotal> out;
    for (const auto& r : db_.query(sql, p)) out.push_back({r.str("d"), r.cents("total"), r.i64("n")});
    return out;
}

SalesTotals ReportRepository::totals(const std::string& from, const std::string& to) {
    Params p;
    std::string sql = "SELECT COALESCE(SUM(s.total_amount), 0) AS total, COUNT(*) AS n FROM sales s" +
                      periodClause(from, to, p);
    SalesTotals t;
    auto row = db_.queryOne(sql, p);
    if (row) {
        t.cents = row->cents("total");
        t.count = row->i64("n");
    }

    Params p2;
    std::string unitsSql =
        "SELECT COALESCE(SUM(i.quantity), 0) AS v FROM sale_items i JOIN sales s ON s.id = i.sale_id" +
        periodClause(from, to, p2);
    t.units = db_.scalarInt(unitsSql, p2);
    return t;
}

std::vector<TopProduct> ReportRepository::topProducts(const std::string& from, const std::string& to, int limit) {
    Params p;
    std::string sql =
        "SELECT i.product_id, i.product_name, i.product_sku, SUM(i.quantity) AS qty, SUM(i.subtotal) AS revenue "
        "FROM sale_items i JOIN sales s ON s.id = i.sale_id" +
        periodClause(from, to, p) +
        "GROUP BY i.product_id, i.product_name, i.product_sku ORDER BY qty DESC, revenue DESC LIMIT " +
        std::to_string(limit);
    std::vector<TopProduct> out;
    for (const auto& r : db_.query(sql, p)) {
        TopProduct t;
        t.productId = r.i64("product_id");
        t.name = r.str("product_name");
        t.sku = r.str("product_sku");
        t.quantity = r.i64("qty");
        t.revenueCents = r.cents("revenue");
        out.push_back(t);
    }
    return out;
}

std::vector<GroupTotal> ReportRepository::byPaymentMethod(const std::string& from, const std::string& to) {
    Params p;
    std::string sql = "SELECT COALESCE(NULLIF(s.payment_channel, ''), s.payment_method) AS label, COUNT(*) AS n, "
                      "SUM(s.total_amount) AS total FROM sales s" +
                      periodClause(from, to, p) +
                      "GROUP BY COALESCE(NULLIF(s.payment_channel, ''), s.payment_method) ORDER BY total DESC";
    std::vector<GroupTotal> out;
    for (const auto& r : db_.query(sql, p)) out.push_back({r.str("label"), r.i64("n"), r.cents("total")});
    return out;
}

std::vector<GroupTotal> ReportRepository::byStaff(const std::string& from, const std::string& to) {
    Params p;
    std::string sql =
        "SELECT u.full_name AS label, COUNT(*) AS n, SUM(s.total_amount) AS total FROM sales s "
        "JOIN users u ON u.id = s.user_id" +
        periodClause(from, to, p) + "GROUP BY u.id, u.full_name ORDER BY total DESC";
    std::vector<GroupTotal> out;
    for (const auto& r : db_.query(sql, p)) out.push_back({r.str("label"), r.i64("n"), r.cents("total")});
    return out;
}

InventoryTotals ReportRepository::inventoryTotals() {
    InventoryTotals t;
    auto row = db_.queryOne(
        "SELECT COUNT(*) AS products, "
        "COALESCE(SUM(CASE WHEN quantity > 0 THEN 1 ELSE 0 END), 0) AS in_stock, "
        "COALESCE(SUM(quantity), 0) AS units, "
        "COALESCE(SUM(CASE WHEN quantity > 0 AND quantity <= min_stock THEN 1 ELSE 0 END), 0) AS low, "
        "COALESCE(SUM(CASE WHEN quantity <= 0 THEN 1 ELSE 0 END), 0) AS out_of_stock, "
        "COALESCE(SUM(quantity * purchase_price), 0) AS cost_value, "
        "COALESCE(SUM(quantity * selling_price), 0) AS retail_value "
        "FROM products WHERE status = 'active'");
    if (row) {
        t.products = row->i64("products");
        t.inStockProducts = row->i64("in_stock");
        t.units = row->i64("units");
        t.low = row->i64("low");
        t.out = row->i64("out_of_stock");
        t.costCents = row->cents("cost_value");
        t.retailCents = row->cents("retail_value");
    }
    return t;
}

std::vector<CategoryStock> ReportRepository::categoryStock() {
    std::vector<CategoryStock> out;
    for (const auto& r : db_.query(
             "SELECT c.name AS name, COUNT(p.id) AS products, COALESCE(SUM(p.quantity), 0) AS units, "
             "COALESCE(SUM(p.quantity * p.purchase_price), 0) AS cost_value, "
             "COALESCE(SUM(p.quantity * p.selling_price), 0) AS retail_value "
             "FROM categories c LEFT JOIN products p ON p.category_id = c.id AND p.status = 'active' "
             "GROUP BY c.id, c.name ORDER BY units DESC, c.name")) {
        CategoryStock c;
        c.name = r.str("name");
        c.products = r.i64("products");
        c.units = r.i64("units");
        c.costCents = r.cents("cost_value");
        c.retailCents = r.cents("retail_value");
        out.push_back(c);
    }
    return out;
}

std::vector<LowStockRow> ReportRepository::lowStock(int limit) {
    std::vector<LowStockRow> out;
    for (const auto& r : db_.query(
             "SELECT id, name, sku, unit, quantity, min_stock FROM products "
             "WHERE status = 'active' AND quantity <= min_stock ORDER BY quantity ASC, name ASC LIMIT " +
             std::to_string(limit))) {
        LowStockRow l;
        l.id = r.i64("id");
        l.name = r.str("name");
        l.sku = r.str("sku");
        l.unit = r.str("unit");
        l.quantity = r.i64("quantity");
        l.minStock = r.i64("min_stock");
        out.push_back(l);
    }
    return out;
}

std::vector<GroupTotal> ReportRepository::collected(const std::string& date) {
    Params p = {date + " 00:00:00", util::addDays(date, 1) + " 00:00:00"};
    p.push_back(p[0]);
    p.push_back(p[1]);
    // The second part covers sales saved before payments were recorded one by one.
    std::vector<GroupTotal> out;
    for (const auto& r : db_.query(
             "SELECT label, SUM(amount) AS total FROM ("
             "SELECT method AS label, CASE WHEN kind = 'refund' THEN -amount ELSE amount END AS amount "
             "FROM payments WHERE created_at >= ? AND created_at < ? "
             "UNION ALL "
             "SELECT COALESCE(NULLIF(s.payment_channel, ''), s.payment_method), "
             "CASE WHEN s.status = 'completed' THEN s.amount_paid ELSE s.total_amount END "
             "FROM sales s WHERE s.created_at >= ? AND s.created_at < ? "
             "AND NOT EXISTS (SELECT 1 FROM payments x WHERE x.sale_id = s.id AND x.kind = 'payment') "
             "AND (s.status = 'completed' OR EXISTS (SELECT 1 FROM payments y WHERE y.sale_id = s.id))"
             ") t GROUP BY label ORDER BY label",
             p)) {
        GroupTotal g;
        g.label = r.str("label");
        g.cents = r.cents("total");
        if (g.cents != 0) out.push_back(g);
    }
    return out;
}

std::vector<ItemSold> ReportRepository::itemsSold(const std::string& date) {
    std::vector<ItemSold> out;
    for (const auto& r : db_.query(
             "SELECT x.kind, x.name, SUM(x.quantity) AS qty, SUM(x.subtotal) AS total FROM ("
             "SELECT sale_id, 'product' AS kind, product_name AS name, quantity, subtotal FROM sale_items "
             "UNION ALL SELECT sale_id, line_type, name, quantity, subtotal FROM sale_lines WHERE line_type <> 'member_owned'"
             ") x JOIN sales s ON s.id = x.sale_id "
             "WHERE s.status = 'completed' AND s.created_at >= ? AND s.created_at < ? "
             "GROUP BY x.kind, x.name ORDER BY x.kind, x.name",
             {date + " 00:00:00", util::addDays(date, 1) + " 00:00:00"})) {
        ItemSold i;
        i.kind = r.str("kind");
        i.name = r.str("name");
        i.quantity = r.i64("qty");
        i.cents = r.cents("total");
        out.push_back(i);
    }
    return out;
}