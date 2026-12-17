#include "ReportService.h"

#include <map>

#include "../core/Errors.h"
#include "../core/Util.h"

namespace {

Json bucket(const std::string& label, long long cents, long long count) {
    Json j = Json::object();
    j["label"] = label;
    j["total"] = util::fromCents(cents);
    j["count"] = count;
    return j;
}

Json groupJson(const std::vector<GroupTotal>& rows) {
    Json arr = Json::array();
    for (const auto& r : rows) arr.push(bucket(r.label, r.cents, r.count));
    return arr;
}

Json topJson(const std::vector<TopProduct>& rows) {
    Json arr = Json::array();
    for (const auto& t : rows) {
        Json j = Json::object();
        j["product_id"] = t.productId;
        j["name"] = t.name;
        j["sku"] = t.sku;
        j["quantity"] = t.quantity;
        j["revenue"] = util::fromCents(t.revenueCents);
        arr.push(j);
    }
    return arr;
}

}  // namespace

void ReportService::normalizePeriod(std::string& from, std::string& to) {
    std::string today = util::today();
    if (to.empty()) to = today;
    if (from.empty()) from = util::addDays(to, -29);
    if (!util::isValidDate(from) || !util::isValidDate(to)) throw badRequest("Please enter valid dates.");
    if (from > to) throw badRequest("The start date must not be after the end date.");
    if (util::daysBetween(from, to) > 730) throw badRequest("Please pick a period of two years or less.");
}

Json ReportService::series(const std::vector<DailyTotal>& daily, const std::string& from, const std::string& to,
                           const std::string& group) {
    Json out = Json::array();

    if (group == "day") {
        std::map<std::string, DailyTotal> byDay;
        for (const auto& d : daily) byDay[d.date] = d;
        for (std::string d = from; d <= to; d = util::addDays(d, 1)) {
            auto it = byDay.find(d);
            out.push(bucket(d, it == byDay.end() ? 0 : it->second.cents, it == byDay.end() ? 0 : it->second.count));
        }
    } else if (group == "week") {
        std::map<std::string, DailyTotal> byWeek;
        for (const auto& d : daily) {
            DailyTotal& w = byWeek[util::weekStart(d.date)];
            w.cents += d.cents;
            w.count += d.count;
        }
        for (std::string w = util::weekStart(from); w <= to; w = util::addDays(w, 7)) {
            auto it = byWeek.find(w);
            out.push(bucket(w, it == byWeek.end() ? 0 : it->second.cents, it == byWeek.end() ? 0 : it->second.count));
        }
    } else {
        std::map<std::string, DailyTotal> byMonth;
        for (const auto& d : daily) {
            DailyTotal& m = byMonth[d.date.substr(0, 7)];
            m.cents += d.cents;
            m.count += d.count;
        }
        for (std::string m = util::monthStart(from); m <= to; m = util::addMonths(m, 1)) {
            std::string key = m.substr(0, 7);
            auto it = byMonth.find(key);
            out.push(bucket(key, it == byMonth.end() ? 0 : it->second.cents, it == byMonth.end() ? 0 : it->second.count));
        }
    }
    return out;
}

Json ReportService::dashboard(const AuthUser& actor, std::string from, std::string to) {
    normalizePeriod(from, to);

    Json out = Json::object();
    Json period = Json::object();
    period["from"] = from;
    period["to"] = to;
    out["period"] = period;

    InventoryTotals inv = reports_.inventoryTotals();
    Json invJson = Json::object();
    invJson["total_products"] = inv.products;
    invJson["items_in_stock"] = inv.inStockProducts;
    invJson["total_units"] = inv.units;
    invJson["low_stock"] = inv.low;
    invJson["out_of_stock"] = inv.out;
    invJson["retail_value"] = util::fromCents(inv.retailCents);
    if (actor.can("inventory.manage")) invJson["cost_value"] = util::fromCents(inv.costCents);
    out["inventory"] = invJson;

    Json charts = Json::object();

    Json cats = Json::array();
    for (const auto& c : reports_.categoryStock()) {
        Json j = Json::object();
        j["label"] = c.name;
        j["products"] = c.products;
        j["units"] = c.units;
        cats.push(j);
    }
    charts["categories"] = cats;

    Json low = Json::array();
    for (const auto& l : reports_.lowStock(10)) {
        Json j = Json::object();
        j["id"] = l.id;
        j["name"] = l.name;
        j["sku"] = l.sku;
        j["unit"] = l.unit;
        j["quantity"] = l.quantity;
        j["min_stock"] = l.minStock;
        low.push(j);
    }
    charts["low_stock"] = low;

    if (actor.can("reports.view")) {
        std::string today = util::today();
        SalesTotals period_t = reports_.totals(from, to);
        SalesTotals todayT = reports_.totals(today, today);
        SalesTotals monthT = reports_.totals(util::monthStart(today), today);

        Json sales = Json::object();
        sales["total"] = util::fromCents(period_t.cents);
        sales["transactions"] = period_t.count;
        sales["items_sold"] = period_t.units;
        sales["average"] = util::fromCents(period_t.count ? period_t.cents / period_t.count : 0);
        sales["today"] = util::fromCents(todayT.cents);
        sales["today_transactions"] = todayT.count;
        sales["month"] = util::fromCents(monthT.cents);
        sales["month_transactions"] = monthT.count;
        out["sales"] = sales;

        auto daily = reports_.dailyTotals(from, to);
        charts["daily"] = series(daily, from, to, "day");
        charts["weekly"] = series(daily, from, to, "week");

        std::string monthsFrom = util::monthStart(util::addMonths(to, -11));
        charts["monthly"] = series(reports_.dailyTotals(monthsFrom, to), monthsFrom, to, "month");
        charts["top_products"] = topJson(reports_.topProducts(from, to, 8));
    }

    out["charts"] = charts;
    return out;
}

Json ReportService::salesReport(std::string from, std::string to, const std::string& groupIn) {
    normalizePeriod(from, to);
    std::string group = (groupIn == "week" || groupIn == "month") ? groupIn : "day";

    Json out = Json::object();
    Json period = Json::object();
    period["from"] = from;
    period["to"] = to;
    period["group"] = group;
    out["period"] = period;

    SalesTotals t = reports_.totals(from, to);
    Json totals = Json::object();
    totals["total"] = util::fromCents(t.cents);
    totals["transactions"] = t.count;
    totals["items_sold"] = t.units;
    totals["average"] = util::fromCents(t.count ? t.cents / t.count : 0);
    out["totals"] = totals;

    out["series"] = series(reports_.dailyTotals(from, to), from, to, group);
    out["top_products"] = topJson(reports_.topProducts(from, to, 15));
    out["by_payment"] = groupJson(reports_.byPaymentMethod(from, to));
    out["by_staff"] = groupJson(reports_.byStaff(from, to));
    return out;
}

Json ReportService::inventoryReport() {
    ProductFilter f;
    f.status = "active";
    f.sortBy = "name";

    Json rows = Json::array();
    for (const auto& p : products_.list(f)) {
        Json j = Json::object();
        j["id"] = p.id;
        j["sku"] = p.sku;
        j["name"] = p.name;
        j["category"] = p.categoryName;
        j["supplier"] = p.supplierName;
        j["unit"] = p.unit;
        j["quantity"] = p.quantity;
        j["min_stock"] = p.minStock;
        j["stock_status"] = p.stockStatus();
        j["purchase_price"] = util::fromCents(p.purchaseCents);
        j["selling_price"] = util::fromCents(p.sellingCents);
        j["cost_value"] = util::fromCents(p.purchaseCents * p.quantity);
        j["retail_value"] = util::fromCents(p.sellingCents * p.quantity);
        rows.push(j);
    }

    InventoryTotals inv = reports_.inventoryTotals();
    Json totals = Json::object();
    totals["products"] = inv.products;
    totals["units"] = inv.units;
    totals["low_stock"] = inv.low;
    totals["out_of_stock"] = inv.out;
    totals["cost_value"] = util::fromCents(inv.costCents);
    totals["retail_value"] = util::fromCents(inv.retailCents);

    Json cats = Json::array();
    for (const auto& c : reports_.categoryStock()) {
        Json j = Json::object();
        j["category"] = c.name;
        j["products"] = c.products;
        j["units"] = c.units;
        j["cost_value"] = util::fromCents(c.costCents);
        j["retail_value"] = util::fromCents(c.retailCents);
        cats.push(j);
    }

    Json out = Json::object();
    out["generated_at"] = util::nowTimestamp();
    out["totals"] = totals;
    out["categories"] = cats;
    out["rows"] = rows;
    return out;
}
