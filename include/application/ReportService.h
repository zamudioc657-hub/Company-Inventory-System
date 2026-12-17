#pragma once

#include "data/IReportRepository.h"

class ReportService
{
public:
    static constexpr int kMaxPageSize = 500;

    explicit ReportService(IReportRepository& repository);

    // Throws ValidationError for bad paging or filter values.
    ReportPage getReport(ReportType type, const ReportFilter& filter,
                         int page, int pageSize);
    ReportOptions getOptions();

private:
    IReportRepository& m_repository;
};
