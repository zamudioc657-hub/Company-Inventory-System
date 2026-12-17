#pragma once

#include <string>

struct SystemHealth
{
    std::string databaseName;
    std::string serverVersion;
    std::string checkedAt;
    int tableCount{};
};
