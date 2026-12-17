#include <doctest/doctest.h>

#include <string>
#include <utility>

#include "application/ReportService.h"
#include "application/ServiceErrors.h"
#include "desktop/ReportActions.h"

namespace
{
    struct FakeReportRepository : IReportRepository
    {
        int calls = 0;
        ReportType type{};
        ReportFilter filter;
        int page = 0;
        int pageSize = 0;

        ReportPage getReport(ReportType requestedType,
                             const ReportFilter& requestedFilter,
                             int requestedPage, int requestedSize) override
        {
            ++calls;
            type = requestedType;
            filter = requestedFilter;
            page = requestedPage;
            pageSize = requestedSize;

            ReportPage report;
            report.columns = {{"Product"}, {"Quantity", true}};
            report.rows = {{"Say \"hi\"", "3"}};
            report.totalRows = 51;
            report.page = requestedPage;
            report.pageSize = requestedSize;
            return report;
        }

        ReportOptions getOptions() override
        {
            ReportOptions options;
            options.products = {{1, "Bolt (B-1)"}};
            return options;
        }
    };
}

TEST_CASE("report service validates paging and dates before querying")
{
    FakeReportRepository repository;
    ReportService service(repository);
    const auto run = [&](ReportFilter filter, int page = 1, int size = 50)
    {
        service.getReport(ReportType::Inventory, filter, page, size);
    };

    CHECK_THROWS_AS(run({}, 0), ValidationError);
    CHECK_THROWS_AS(run({}, 1, 0), ValidationError);
    CHECK_THROWS_AS(run({}, 1, 501), ValidationError);
    CHECK_THROWS_AS(run({"2026-02-30"}), ValidationError);
    CHECK_THROWS_AS(run({"2026-1-05"}), ValidationError);
    CHECK_THROWS_AS(run({"", "tomorrow"}), ValidationError);
    CHECK_THROWS_AS(run({"2026-03-02", "2026-03-01"}), ValidationError);
    CHECK_THROWS_AS(run({"", "", -1}), ValidationError);
    CHECK(repository.calls == 0);

    CHECK_NOTHROW(run({"2028-02-29", "2028-02-29"}, 3, 500));
    CHECK(repository.calls == 1);
}

TEST_CASE("get_report passes filters through and returns a page")
{
    FakeReportRepository repository;
    ReportService service(repository);
    MessageHandler handler;
    registerReportActions(handler,
                          [&]() -> ReportService& { return service; });

    const std::string response = handler.handle(
        R"({"id":"1","action":"get_report","data":{"report":"stock_out",)"
        R"("dateFrom":"2026-01-01","productId":4,"categoryId":5,)"
        R"("supplierId":6,"page":2,"pageSize":25}})");

    CHECK(repository.type == ReportType::StockOut);
    CHECK(repository.filter.dateFrom == "2026-01-01");
    CHECK(repository.filter.dateTo.empty());
    CHECK(repository.filter.productId == 4);
    CHECK(repository.filter.categoryId == 5);
    CHECK(repository.filter.supplierId == 6);
    CHECK(repository.page == 2);
    CHECK(repository.pageSize == 25);
    CHECK(response.find(R"("rows":[["Say \"hi\"","3"]])") !=
          std::string::npos);
    CHECK(response.find(R"("totalRows":51)") != std::string::npos);
}

TEST_CASE("report actions reject bad input and list filter options")
{
    FakeReportRepository repository;
    ReportService service(repository);
    MessageHandler handler;
    registerReportActions(handler,
                          [&]() -> ReportService& { return service; });

    CHECK(handler.handle(
              R"({"id":"1","action":"get_report","data":{"report":"x"}})")
              .find("Unknown report.") != std::string::npos);
    CHECK(handler.handle(
              R"({"id":"2","action":"get_report",)"
              R"("data":{"report":"products","productId":1.5}})")
              .find("\"ok\":false") != std::string::npos);
    CHECK(repository.calls == 0);

    CHECK(handler.handle(R"({"id":"3","action":"get_report_options"})")
              .find(R"x("products":[{"id":1,"name":"Bolt (B-1)"}])x") !=
          std::string::npos);
}

TEST_CASE("get_transactions queries movements with type and reference")
{
    FakeReportRepository repository;
    ReportService service(repository);
    MessageHandler handler;
    registerReportActions(handler,
                          [&]() -> ReportService& { return service; });

    handler.handle(R"({"id":"1","action":"get_transactions",)"
                   R"("data":{"type":"ADJUSTMENT","reference":"PO_1"}})");
    CHECK(repository.type == ReportType::StockMovement);
    CHECK(repository.filter.movementType == "ADJUSTMENT");
    CHECK(repository.filter.reference == "PO_1");

    CHECK(handler.handle(
              R"({"id":"2","action":"get_transactions","data":{"type":"X"}})")
              .find("\"ok\":false") != std::string::npos);
    CHECK(repository.calls == 1);
}

TEST_CASE("get_transactions applies the recorded user filter")
{
    FakeReportRepository repository;
    ReportService service(repository);
    MessageHandler handler;
    registerReportActions(handler,
                          [&]() -> ReportService& { return service; });

    handler.handle(R"({"id":"1","action":"get_transactions",)"
                   R"("data":{"userId":12}})");
    CHECK(repository.filter.userId == 12);
    CHECK(repository.calls == 1);

    handler.handle(R"({"id":"2","action":"get_transactions",)"
                   R"("data":{"userId":-1}})");
    CHECK(repository.calls == 1);
}

TEST_CASE("get_report accepts the management reports and returns totals")
{
    struct TotalsRepository : FakeReportRepository
    {
        ReportPage getReport(ReportType requestedType,
                             const ReportFilter& requestedFilter,
                             int requestedPage, int requestedSize) override
        {
            ReportPage report = FakeReportRepository::getReport(
                requestedType, requestedFilter, requestedPage, requestedSize);
            report.totals = {{"Closing stock", "12"}};
            return report;
        }
    };

    TotalsRepository repository;
    ReportService service(repository);
    MessageHandler handler;
    registerReportActions(handler,
                          [&]() -> ReportService& { return service; });

    const std::pair<const char*, ReportType> reports[] = {
        {"valuation", ReportType::Valuation},
        {"out_of_stock", ReportType::OutOfStock},
        {"movement_summary", ReportType::MovementSummary},
        {"product_performance", ReportType::ProductPerformance},
        {"supplier_performance", ReportType::SupplierPerformance},
        {"adjustments", ReportType::Adjustment},
        {"discrepancies", ReportType::Discrepancy},
        {"monthly_comparison", ReportType::MonthlyComparison},
        {"reconciliation", ReportType::Reconciliation}};
    for (const auto& [name, type] : reports)
    {
        const std::string response = handler.handle(
            std::string(R"({"id":"1","action":"get_report",)") +
            R"("data":{"report":")" + name + R"("}})");
        CHECK(repository.type == type);
        CHECK(response.find(
                  R"("totals":[{"label":"Closing stock","value":"12"}])") !=
              std::string::npos);
    }
}
