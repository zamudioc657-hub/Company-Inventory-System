#pragma once

#include "data/IDashboardRepository.h"

class DatabaseConnection;

class DashboardRepository : public IDashboardRepository
{
public:
    explicit DashboardRepository(DatabaseConnection& db);

    DashboardStats getStats() override;

private:
    DatabaseConnection& m_db;
};
