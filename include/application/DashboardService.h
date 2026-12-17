#pragma once

#include "data/IDashboardRepository.h"

class DashboardService
{
public:
    explicit DashboardService(IDashboardRepository& repository);

    DashboardStats getStats();

private:
    IDashboardRepository& m_repository;
};
