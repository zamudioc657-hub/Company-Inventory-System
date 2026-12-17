#pragma once

#include <string>

struct SystemSettings
{
    std::string companyName = "Company Inventory System";
    std::string dateFormat = "yyyy-MM-dd";
    std::string timeFormat = "24h";
    std::string reportingPeriod = "30";
    std::string theme = "system";
    int pageSize = 25;
};
