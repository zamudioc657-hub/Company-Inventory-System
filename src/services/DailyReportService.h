#pragma once

#include <string>
#include <vector>

#include "../core/Json.h"
#include "../repositories/ReportRepository.h"
#include "../repositories/SaleRepository.h"
#include "../repositories/SettingsRepository.h"
#include "ExportService.h"

struct DailyReport {
    std::string date;
    std::vector<Sale> transactions;  // every transaction of the day, voided ones included
    std::vector<GroupTotal> collected;  // money received minus refunds on that day, per payment method
    std::vector<ItemSold> items;        // products, services and rentals of completed transactions
    long long completed = 0, salesCents = 0, voided = 0, voidedCents = 0, unpaidCents = 0, collectedCents = 0;
};

// Daily sales report, always computed from the recorded transactions.
class DailyReportService {
public:
    DailyReportService(ReportRepository& reports, SaleRepository& sales, SettingsRepository& settings)
        : reports_(reports), sales_(sales), settings_(settings) {}

    // Sales calendar: every day of a month ("YYYY-MM", "" = this month) with its completed sales, the month total,
    // the month-to-date figure and the previous month. Uses the same figures as the dashboard and reports.
    Json calendar(const std::string& month);
    CsvFile calendarPdf(const std::string& month);  // the month grid itself, for export and printing
    // Any list shown on the screen as a PDF: { title, columns: [..], rows: [[..], ..] }
    CsvFile tablePdf(const Json& body);

    DailyReport build(const std::string& date);  // "" = today
    Json json(const std::string& date);
    CsvFile csv(const std::string& date);
    CsvFile pdf(const std::string& date);
    // the Sales History list exactly as filtered on screen
    CsvFile historyPdf(const std::vector<Sale>& sales, const std::string& filterText, const std::string& title = "SALES HISTORY");

private:
    ReportRepository& reports_;
    SaleRepository& sales_;
    SettingsRepository& settings_;
};
