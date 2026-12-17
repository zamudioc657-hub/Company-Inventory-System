#include "desktop/AuditActions.h"

#include <cmath>
#include <algorithm>
#include <limits>
#include <string>

#include "application/AuditService.h"
#include "application/ServiceErrors.h"
#include "desktop/Json.h"
#include "desktop/MessageHandler.h"

namespace
{
    int requestedLimit(const json::Value& data)
    {
        const json::Value* value = data.find("limit");
        if (!value)
            return 100;
        if (value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 1 ||
            value->number > std::numeric_limits<int>::max())
            throw ValidationError("Limit must be a positive whole number.");
        return static_cast<int>(value->number);
    }

    std::string toJson(const AuditEntry& entry)
    {
        return "{\"id\":" + std::to_string(entry.id) +
               ",\"actorUserId\":" + std::to_string(entry.actorUserId) +
               ",\"actorUsername\":" + json::quote(entry.actorUsername) +
               ",\"action\":" + json::quote(entry.action) +
               ",\"entityType\":" + json::quote(entry.entityType) +
               ",\"entityId\":" + json::quote(entry.entityId) +
               ",\"description\":" + json::quote(entry.description) +
               ",\"previousValue\":" + json::quote(entry.previousValue) +
               ",\"newValue\":" + json::quote(entry.newValue) +
               ",\"createdAt\":" + json::quote(entry.createdAt) + "}";
    }
}

void registerAuditActions(MessageHandler& handler,
                          AuditServiceProvider provider,
                          AuditAuthenticationProvider authentication)
{
    handler.registerAction(
        "get_audit_logs",
        [provider, authentication](const json::Value& data)
        {
            const auto token = data.getString("sessionToken");
            if (!token || token->empty())
                throw ValidationError("Authentication required.");
            const User actor =
                authentication().requireCurrentUser(*token);
            if (std::find(actor.permissions.begin(), actor.permissions.end(),
                          "audit.view") == actor.permissions.end())
                throw ValidationError(
                    "You are not authorized to perform this action.");

            int limit = requestedLimit(data);
            if (actor.role == "admin")
                limit = std::min(limit, 100);
            else if (actor.role != "super_admin")
                throw ValidationError(
                    "You are not authorized to perform this action.");

            std::string response = "{\"entries\":[";
            bool first = true;
            for (const AuditEntry& entry :
                 provider().listRecent(limit))
            {
                if (!first)
                    response += ',';
                first = false;
                response += toJson(entry);
            }
            return response + "]}";
        });
}
