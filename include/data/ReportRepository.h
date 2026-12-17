#pragma once

#include "data/IReportRepository.h"

class DatabaseConnection;

class ReportRepository : public IReportRepository
{
public:
    explicit ReportRepository(DatabaseConnection& db);

    ReportPage getReport(ReportType type, const ReportFilter& filter,
                         int page, int pageSize) override;
    ReportOptions getOptions() override;

private:
    DatabaseConnection& m_db;
};
