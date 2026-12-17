#pragma once

#include <string>

struct AuditEntry
{
    long long id{};
    int actorUserId{};
    std::string actorUsername;
    std::string action;
    std::string entityType;
    std::string entityId;
    std::string description;
    std::string previousValue;
    std::string newValue;
    std::string createdAt;
};
