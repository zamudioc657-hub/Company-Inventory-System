#pragma once

#include "domain/DashboardStats.h"

class IDashboardRepository
{
public:
    virtual ~IDashboardRepository() = default;
    virtual DashboardStats getStats() = 0;
};
