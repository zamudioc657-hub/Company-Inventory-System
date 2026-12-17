#include "ExportService.h"

#include "../core/Util.h"
#include "ReportService.h"

namespace {

const char* kBom = "\xEF\xBB\xBF";

std::string statusLabel(const Product& p) {
    std::string s = p.stockStatus();
    if (s == "out_of_stock") return "Out of Stock";
    if (s == "low_stock") return "Low Stock";
    return "In Stock";
}

std::string productStatus(const Product& p) { return p.status == "archived" ? "Archived" : "Active"; }

}  // namespace

CsvFile ExportService::inventory() {
    ProductFilter f;
    f.status = "all";
    f.sortBy = "name";

    std::string out = kBom;
    out += util::csvLine({"Product ID", "Product Code", "Product Name", "Category", "Supplier", "Unit",
                          "Purchase Price (USD)", "Selling Price (USD)", "Quantity", "Minimum Stock", "Stock Status",
                          "Product Status", "Date Added", "Last Updated"});
    for (const auto& p : products_.list(f)) {
        out += util::csvLine({std::to_string(p.id), util::csvText(p.sku), util::csvText(p.name),
                              util::csvText(p.categoryName), util::csvText(p.supplierName), util::csvText(p.unit),
                              util::money(p.purchaseCents), util::money(p.sellingCents), std::to_string(p.quantity),
                              std::to_string(p.minStock), statusLabel(p), productStatus(p), p.createdAt, p.updatedAt});
    }
    return {"inventory_" + util::today() + ".csv", out};
}

CsvFile ExportService::inventoryReport() {
    ProductFilter f;
    f.status = "active";
    f.sortBy = "name";

    std::string out = kBom;
    out += util::csvLine({"Product Code", "Product Name", "Category", "Unit", "Quantity", "Minimum Stock",
                          "Stock Status", "Purchase Price (USD)", "Selling Price (USD)", "Stock Value at Cost (USD)",
                          "Stock Value at Retail (USD)"});
    long long units = 0, cost = 0, retail = 0;
    for (const auto& p : products_.list(f)) {
        long long c = p.purchaseCents * p.quantity;
        long long r = p.sellingCents * p.quantity;
        units += p.quantity;
        cost += c;
        retail += r;
        out += util::csvLine({util::csvText(p.sku), util::csvText(p.name), util::csvText(p.categoryName),
                              util::csvText(p.unit), std::to_string(p.quantity), std::to_string(p.minStock),
                              statusLabel(p), util::money(p.purchaseCents), util::money(p.sellingCents),
                              util::money(c), util::money(r)});
    }
    out += util::csvLine({"", "TOTAL", "", "", std::to_string(units), "", "", "", "", util::money(cost),
                          util::money(retail)});
    return {"inventory_report_" + util::today() + ".csv", out};
}

CsvFile ExportService::salesRecords(const std::string& fromIn, const std::string& toIn) {
    std::string from = fromIn, to = toIn;
    ReportService::normalizePeriod(from, to);

    SaleFilter f;
    f.from = from;
    f.to = to;
    f.limit = 100000;

    std::string out = kBom;
    out += util::csvLine({"Transaction ID", "Receipt No", "Date and Time", "Staff", "Payment Method", "Status",
                          "Product Code", "Product Name", "Quantity", "Unit Price (USD)", "Subtotal (USD)"});
    // oldest first reads better in a spreadsheet
    auto sales = sales_.list(f);
    for (auto it = sales.rbegin(); it != sales.rend(); ++it) {
        auto full = sales_.findById(it->id);
        if (!full) continue;
        for (const auto& item : full->items) {
            out += util::csvLine({util::csvText(full->transactionNo), util::csvText(full->receiptNo), full->createdAt,
                                  util::csvText(full->staffName), full->paymentMethod,
                                  full->status == "voided" ? "Voided" : "Completed", util::csvText(item.sku),
                                  util::csvText(item.name), std::to_string(item.quantity), util::money(item.unitCents),
                                  util::money(item.subtotalCents)});
        }
    }
    return {"sales_records_" + from + "_to_" + to + ".csv", out};
}

CsvFile ExportService::transactions(const std::string& fromIn, const std::string& toIn) {
    std::string from = fromIn, to = toIn;
    ReportService::normalizePeriod(from, to);

    SaleFilter f;
    f.from = from;
    f.to = to;
    f.limit = 100000;

    std::string out = kBom;
    out += util::csvLine({"Transaction ID", "Receipt No", "Date and Time", "Staff", "Payment Method", "Items (units)",
                          "Total Amount (USD)", "Amount Received (USD)", "Change (USD)", "Status", "Void Reason"});
    auto sales = sales_.list(f);
    for (auto it = sales.rbegin(); it != sales.rend(); ++it) {
        out += util::csvLine({util::csvText(it->transactionNo), util::csvText(it->receiptNo), it->createdAt,
                              util::csvText(it->staffName), it->paymentMethod, std::to_string(it->itemCount),
                              util::money(it->totalCents), util::money(it->receivedCents), util::money(it->changeCents),
                              it->status == "voided" ? "Voided" : "Completed", util::csvText(it->voidReason)});
    }
    return {"transaction_history_" + from + "_to_" + to + ".csv", out};
}
