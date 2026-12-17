#pragma once

#include "domain/Report.h"

class IReportRepository
{
public:
    virtual ~IReportRepository() = default;

    // page is 1-based. totalRows counts every row matching the filter.
    virtual ReportPage getReport(ReportType type, const ReportFilter& filter,
                                 int page, int pageSize) = 0;
    virtual ReportOptions getOptions() = 0;
};
