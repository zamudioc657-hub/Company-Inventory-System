#include "application/DashboardService.h"

DashboardService::DashboardService(IDashboardRepository& repository)
    : m_repository(repository)
{
}

DashboardStats DashboardService::getStats()
{
    return m_repository.getStats();
}
