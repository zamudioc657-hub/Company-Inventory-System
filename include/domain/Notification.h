#pragma once

#include <string>

struct Notification
{
    long long id{};
    std::string type;
    std::string title;
    std::string message;
    std::string entityType;
    std::string entityId;
    std::string createdAt;
    std::string readAt;
};
