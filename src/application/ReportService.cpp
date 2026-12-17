#include "application/ReportService.h"

#include <chrono>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    // Accepts only a real calendar date written as YYYY-MM-DD.
    bool isDate(const std::string& value)
    {
        if (value.size() != 10 || value[4] != '-' || value[7] != '-')
            return false;
        for (size_t i = 0; i < value.size(); ++i)
            if (i != 4 && i != 7 && (value[i] < '0' || value[i] > '9'))
                return false;

        const std::chrono::year_month_day date{
            std::chrono::year(std::stoi(value.substr(0, 4))),
            std::chrono::month(std::stoi(value.substr(5, 2))),
            std::chrono::day(std::stoi(value.substr(8, 2)))};
        // MariaDB DATETIME values start at year 1000.
        return date.ok() && static_cast<int>(date.year()) >= 1000;
    }
}

ReportService::ReportService(IReportRepository& repository)
    : m_repository(repository)
{
}

ReportPage ReportService::getReport(ReportType type,
                                    const ReportFilter& filter,
                                    int page, int pageSize)
{
    if (page < 1)
        throw ValidationError("Page must be 1 or greater.");
    if (pageSize < 1 || pageSize > kMaxPageSize)
        throw ValidationError("Page size must be between 1 and 500.");
    if (!filter.dateFrom.empty() && !isDate(filter.dateFrom))
        throw ValidationError("'From' date must be a valid YYYY-MM-DD date.");
    if (!filter.dateTo.empty() && !isDate(filter.dateTo))
        throw ValidationError("'To' date must be a valid YYYY-MM-DD date.");
    // YYYY-MM-DD strings sort chronologically.
    if (!filter.dateFrom.empty() && !filter.dateTo.empty() &&
        filter.dateFrom > filter.dateTo)
        throw ValidationError("'From' date cannot be after 'To' date.");
    if (filter.productId < 0 || filter.categoryId < 0 ||
        filter.supplierId < 0 || filter.userId < 0)
        throw ValidationError("Filter ids cannot be negative.");

    if (!filter.movementType.empty() && filter.movementType != "IN" &&
        filter.movementType != "OUT" && filter.movementType != "ADJUSTMENT")
        throw ValidationError("Movement type must be IN, OUT or ADJUSTMENT.");
    if (filter.reference.size() > 400)  // 100 characters of UTF-8
        throw ValidationError("Reference search is too long.");

    return m_repository.getReport(type, filter, page, pageSize);
}

ReportOptions ReportService::getOptions()
{
    return m_repository.getOptions();
}
