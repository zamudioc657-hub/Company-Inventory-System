#include "DailyReportService.h"

#include <algorithm>
#include <functional>
#include <map>

#include "../core/Errors.h"
#include "../core/Pdf.h"
#include "../core/Util.h"

namespace {

// left-aligned (or right-aligned) text in a fixed-width column, cut if too long
std::string cell(std::string s, size_t width, bool right = false) {
    if (s.size() > width) s.resize(width);
    std::string pad(width - s.size(), ' ');
    return right ? pad + s : s + pad;
}

std::string customerName(const Sale& s) { return s.memberName.empty() ? "-" : s.memberName; }
std::string statusText(const Sale& s) { return s.status == "voided" ? "voided" : s.paymentStatus; }

}  // namespace

DailyReport DailyReportService::build(const std::string& dateIn) {
    DailyReport r;
    r.date = dateIn.empty() ? util::today() : dateIn;
    if (!util::isValidDate(r.date)) throw badRequest("Please enter a valid date.");

    SaleFilter f;
    f.from = f.to = r.date;
    f.limit = 100000;
    r.transactions = sales_.list(f);
    for (const auto& s : r.transactions) {
        if (s.status == "voided") {
            ++r.voided;
            r.voidedCents += s.totalCents;
            continue;
        }
        ++r.completed;
        r.salesCents += s.totalCents;
        r.unpaidCents += s.totalCents - s.paidCents;
    }
    r.collected = reports_.collected(r.date);
    for (const auto& c : r.collected) r.collectedCents += c.cents;
    r.items = reports_.itemsSold(r.date);
    return r;
}

Json DailyReportService::json(const std::string& date) {
    DailyReport r = build(date);
    Json summary = Json::object();
    summary["completed"] = r.completed;
    summary["total_sales"] = util::fromCents(r.salesCents);
    summary["collected"] = util::fromCents(r.collectedCents);
    summary["unpaid"] = util::fromCents(r.unpaidCents);
    summary["voided"] = r.voided;
    summary["voided_total"] = util::fromCents(r.voidedCents);

    Json methods = Json::array();
    for (const auto& c : r.collected) {
        Json m = Json::object();
        m["method"] = c.label;
        m["amount"] = util::fromCents(c.cents);
        methods.push(m);
    }
    Json items = Json::array();
    for (const auto& i : r.items) {
        Json m = Json::object();
        m["kind"] = i.kind;
        m["name"] = i.name;
        m["quantity"] = i.quantity;
        m["amount"] = util::fromCents(i.cents);
        items.push(m);
    }
    Json sales = Json::array();
    for (const auto& s : r.transactions) sales.push(toJson(s, false));

    Json j = Json::object();
    j["date"] = r.date;
    j["summary"] = summary;
    j["methods"] = methods;
    j["items"] = items;
    j["transactions"] = sales;
    return j;
}

CsvFile DailyReportService::csv(const std::string& date) {
    DailyReport r = build(date);
    std::string c = "\xEF\xBB\xBF";
    auto row = [&c](const std::vector<std::string>& cells) {
        for (size_t i = 0; i < cells.size(); ++i) c += (i ? "," : "") + util::csvText(cells[i]);
        c += "\r\n";
    };
    row({"Daily sales report", r.date});
    row({});
    row({"Completed transactions", std::to_string(r.completed)});
    row({"Total sales", util::money(r.salesCents)});
    row({"Money collected", util::money(r.collectedCents)});
    row({"Still unpaid", util::money(r.unpaidCents)});
    row({"Voided transactions", std::to_string(r.voided), util::money(r.voidedCents)});
    row({});
    row({"Collected by payment method", "Amount"});
    for (const auto& m : r.collected) row({m.label, util::money(m.cents)});
    row({});
    row({"Sold", "Name", "Quantity", "Amount"});
    for (const auto& i : r.items) row({i.kind, i.name, std::to_string(i.quantity), util::money(i.cents)});
    row({});
    row({"Time", "Transaction", "Receipt", "Customer", "Staff", "Type", "Payment", "Status", "Total", "Paid"});
    for (const auto& s : r.transactions)
        row({s.createdAt.substr(11, 5), s.transactionNo, s.receiptNo, customerName(s), s.staffName, s.transactionType,
             s.paymentMethod, statusText(s), util::money(s.totalCents), util::money(s.paidCents)});
    return {"daily-sales-" + r.date + ".csv", c};
}

CsvFile DailyReportService::pdf(const std::string& date) {
    DailyReport r = build(date);
    std::string currency = settings_.get("currency_symbol", "$");
    if (currency == "\xE2\x82\xB1") currency = "PHP";  // the built-in PDF font has no peso sign

    std::vector<::pdf::Line> lines;
    auto add = [&lines](const std::string& text, bool bold = false) { lines.push_back({text, bold}); };
    auto total = [&add](const std::string& label, const std::string& value) { add(cell(label, 30) + cell(value, 16, true)); };

    add(settings_.get("company_name", "El Paso Firing Range"), true);
    add("DAILY SALES REPORT - " + r.date, true);
    add("Generated " + util::nowTimestamp() + ". Amounts in " + currency + ".");
    add("");
    add("SUMMARY", true);
    total("Completed transactions", std::to_string(r.completed));
    total("Total sales", util::money(r.salesCents));
    total("Money collected", util::money(r.collectedCents));
    total("Still unpaid", util::money(r.unpaidCents));
    total("Voided (" + std::to_string(r.voided) + ")", util::money(r.voidedCents));
    add("");
    add("COLLECTED BY PAYMENT METHOD", true);
    if (r.collected.empty()) add("None");
    for (const auto& m : r.collected) total(m.label, util::money(m.cents));
    add("");
    add("ITEMS SOLD AND SERVICES", true);
    add(cell("Kind", 10) + cell("Name", 60) + cell("Qty", 8, true) + cell("Amount", 16, true), true);
    for (const auto& i : r.items)
        add(cell(i.kind, 10) + cell(i.name, 60) + cell(std::to_string(i.quantity), 8, true) +
            cell(util::money(i.cents), 16, true));
    add("");
    add("TRANSACTIONS", true);
    add(cell("Time", 6) + cell("Transaction", 19) + cell("Customer", 22) + cell("Payment", 15) + cell("Status", 9) +
            cell("Total", 12, true) + cell("Paid", 12, true),
        true);
    for (const auto& s : r.transactions)
        add(cell(s.createdAt.substr(11, 5), 6) + cell(s.transactionNo, 19) + cell(customerName(s), 21) + " " +
            cell(s.paymentMethod, 14) + " " + cell(statusText(s), 9) + cell(util::money(s.totalCents), 11, true) +
            cell(util::money(s.paidCents), 12, true));
    if (r.transactions.empty()) add("No transactions on this date.");

    return {"daily-sales-" + r.date + ".pdf", ::pdf::textDocument(lines)};
}

CsvFile DailyReportService::historyPdf(const std::vector<Sale>& sales, const std::string& filterText, const std::string& title) {
    std::string currency = settings_.get("currency_symbol", "$");
    if (currency == "\xE2\x82\xB1") currency = "PHP";

    std::vector<::pdf::Line> lines;
    lines.push_back({settings_.get("company_name", "El Paso Firing Range"), true});
    lines.push_back({title, true});
    lines.push_back({"Filter: " + filterText});
    lines.push_back({"Generated " + util::nowTimestamp() + ". Amounts in " + currency + "."});
    lines.push_back({""});
    lines.push_back({cell("Date and time", 17) + cell("Transaction", 19) + cell("Customer", 20) + cell("Payment", 15) +
                         cell("Status", 9) + cell("Total", 15, true),
                     true});
    long long completed = 0, total = 0;
    for (const auto& s : sales) {
        if (s.status == "completed") {
            ++completed;
            total += s.totalCents;
        }
        lines.push_back({cell(s.createdAt.substr(0, 16), 17) + cell(s.transactionNo, 19) + cell(customerName(s), 19) + " " +
                         cell(s.paymentMethod, 14) + " " + cell(statusText(s), 9) + cell(util::money(s.totalCents), 15, true)});
    }
    lines.push_back({""});
    lines.push_back({std::to_string(sales.size()) + " transactions listed. " + std::to_string(completed) +
                         " completed, total " + util::money(total) + ".",
                     true});
    return {"sales-history.pdf", ::pdf::textDocument(lines)};
}

namespace {

Json totalsJson(const std::string& month, const std::string& from, const std::string& to, const SalesTotals& t) {
    Json j = Json::object();
    j["month"] = month;
    j["from"] = from;
    j["to"] = to;
    j["total"] = util::fromCents(t.cents);
    j["count"] = t.count;
    j["average"] = util::fromCents(t.count ? t.cents / t.count : 0);
    return j;
}

}  // namespace

CsvFile DailyReportService::tablePdf(const Json& body) {
    const size_t kMaxRows = 3000, kMaxColumns = 12, kLine = 96;
    std::string title = util::trim(body.at("title").str()).substr(0, 80);
    if (title.empty()) title = "LIST";
    const Json& columns = body.at("columns");
    const Json& rows = body.at("rows");
    if (!columns.isArray() || columns.size() == 0 || columns.size() > kMaxColumns || !rows.isArray())
        throw badRequest("There is no list to export.");
    if (rows.size() > kMaxRows) throw badRequest("This list is too long to export (more than 3,000 rows).");

    size_t n = columns.size();
    std::vector<size_t> width(n);
    auto text = [](const Json& j) { return util::trim(j.str()).substr(0, 200); };
    for (size_t c = 0; c < n; ++c) width[c] = text(columns.at(c)).size();
    for (const auto& r : rows.items()) {
        if (!r.isArray()) throw badRequest("The list is not valid.");
        for (size_t c = 0; c < n && c < r.size(); ++c) width[c] = std::max(width[c], text(r.at(c)).size());
    }
    size_t room = kLine - (n - 1) * 2, sum = 0;
    for (size_t w : width) sum += w;
    if (sum > room)  // too wide for the page: every column gets its share, at least 4 characters
        for (auto& w : width) w = std::max<size_t>(4, w * room / sum);

    auto line = [&](const std::function<std::string(size_t)>& cellText) {
        std::string out;
        for (size_t c = 0; c < n; ++c) out += (c ? "  " : "") + cell(cellText(c), width[c]);
        return out;
    };
    std::string currency = settings_.get("currency_symbol", "$");
    if (currency == "\xE2\x82\xB1") currency = "PHP";

    std::vector<::pdf::Line> lines;
    lines.push_back({settings_.get("company_name", "El Paso Firing Range"), true});
    lines.push_back({title, true});
    lines.push_back({"Generated " + util::nowTimestamp() + ". Amounts in " + currency + "."});
    lines.push_back({""});
    lines.push_back({line([&](size_t c) { return text(columns.at(c)); }), true});
    for (const auto& r : rows.items()) lines.push_back({line([&](size_t c) { return c < r.size() ? text(r.at(c)) : std::string(); })});
    lines.push_back({""});
    lines.push_back({std::to_string(rows.size()) + " rows.", true});
    return {"list.pdf", ::pdf::textDocument(lines)};
}

// The calendar page itself as a PDF: one box per day with its total and number of sales, Monday first.
CsvFile DailyReportService::calendarPdf(const std::string& monthIn) {
    std::string month = monthIn.empty() ? util::today().substr(0, 7) : monthIn;
    if (month.size() != 7 || month[4] != '-' || !util::isValidDate(month + "-01")) throw badRequest("Please choose a valid month.");
    std::string from = month + "-01";
    std::string to = util::addDays(util::addMonths(from, 1), -1);
    int year = std::stoi(month.substr(0, 4)), mon = std::stoi(month.substr(5, 2));
    int length = std::stoi(to.substr(8, 2));
    static const int offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};  // Sakamoto: weekday of the 1st (0 = Sunday)
    int y = year - (mon < 3 ? 1 : 0);
    int lead = ((y + y / 4 - y / 100 + y / 400 + offsets[mon - 1] + 1) % 7 + 6) % 7;

    std::map<int, DailyTotal> byDay;
    for (const auto& d : reports_.dailyTotals(from, to)) byDay[std::stoi(d.date.substr(8, 2))] = d;
    SalesTotals t = reports_.totals(from, to);
    std::string currency = settings_.get("currency_symbol", "$");
    if (currency == "\xE2\x82\xB1") currency = "PHP";

    static const char* months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    std::vector<::pdf::Line> lines;
    lines.push_back({settings_.get("company_name", "El Paso Firing Range"), true});
    lines.push_back({std::string("SALES CALENDAR - ") + months[mon - 1] + " " + std::to_string(year), true});
    lines.push_back({"Completed sales only. Generated " + util::nowTimestamp() + ". Amounts in " + currency + "."});
    lines.push_back({"Total " + util::money(t.cents) + "   Transactions " + std::to_string(t.count) + "   Average " +
                     util::money(t.count ? t.cents / t.count : 0)});
    lines.push_back({""});
    const size_t w = 13;
    std::string rule(w * 7, '-');
    std::string head;
    for (const char* name : {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"}) head += cell(name, w);
    lines.push_back({head, true});
    for (int start = 1 - lead; start <= length; start += 7) {
        std::string a, b, c;
        for (int i = 0; i < 7; ++i) {
            int day = start + i;
            if (day < 1 || day > length) { a += cell("", w); b += cell("", w); c += cell("", w); continue; }
            a += cell(std::to_string(day), w);
            auto it = byDay.find(day);
            b += cell(it == byDay.end() ? "" : util::money(it->second.cents), w - 1) + " ";
            c += cell(it == byDay.end() ? "" : std::to_string(it->second.count) + (it->second.count == 1 ? " sale" : " sales"), w);
        }
        lines.push_back({rule});
        lines.push_back({a, true});
        lines.push_back({b});
        lines.push_back({c});
    }
    lines.push_back({rule});
    return {"sales-calendar-" + month + ".pdf", ::pdf::textDocument(lines)};
}

Json DailyReportService::calendar(const std::string& monthIn) {
    std::string today = util::today();
    std::string month = monthIn.empty() ? today.substr(0, 7) : monthIn;
    if (month.size() != 7 || month[4] != '-' || !util::isValidDate(month + "-01")) throw badRequest("Please choose a valid month.");

    std::string from = month + "-01";
    std::string to = util::addDays(util::addMonths(from, 1), -1);
    std::string previousFrom = util::addMonths(from, -1);
    std::string previousTo = util::addDays(from, -1);

    Json days = Json::array();
    for (const auto& d : reports_.dailyTotals(from, to)) {
        Json j = Json::object();
        j["date"] = d.date;
        j["total"] = util::fromCents(d.cents);
        j["count"] = d.count;
        days.push(j);
    }

    Json j = Json::object();
    j["today"] = today;
    j["days"] = days;
    j["month"] = totalsJson(month, from, to, reports_.totals(from, to));
    // month to date: from the 1st until today, only for the month that is running now
    if (from <= today && today <= to) j["to_date"] = totalsJson(month, from, today, reports_.totals(from, today));
    j["previous"] = totalsJson(previousFrom.substr(0, 7), previousFrom, previousTo, reports_.totals(previousFrom, previousTo));
    return j;
}
