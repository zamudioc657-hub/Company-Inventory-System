#include "desktop/NotificationActions.h"

#include <cmath>
#include <limits>
#include <string>

#include "application/ServiceErrors.h"
#include "desktop/Json.h"

namespace
{
    long long notificationId(const json::Value& data)
    {
        const json::Value* value = data.find("id");
        if (!value || value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 1 ||
            value->number > 9007199254740991.0)
            throw ValidationError("A valid notification id is required.");
        return static_cast<long long>(value->number);
    }

    std::string toJson(const Notification& item)
    {
        return "{\"id\":" + std::to_string(item.id) +
               ",\"type\":" + json::quote(item.type) +
               ",\"title\":" + json::quote(item.title) +
               ",\"message\":" + json::quote(item.message) +
               ",\"entityType\":" + json::quote(item.entityType) +
               ",\"entityId\":" + json::quote(item.entityId) +
               ",\"createdAt\":" + json::quote(item.createdAt) +
               ",\"readAt\":" + json::quote(item.readAt) + "}";
    }
}

void registerNotificationActions(
    MessageHandler& handler, NotificationServiceProvider provider,
    AuthenticationServiceProvider authentication)
{
    const auto actor = [authentication](const json::Value& data)
    {
        const auto token = data.getString("sessionToken");
        if (!token || token->empty())
            throw ValidationError("Authentication required.");
        return authentication().requireCurrentUser(*token);
    };

    handler.registerAction(
        "get_notifications",
        [provider, actor](const json::Value& data) -> std::string
        {
            const NotificationList list = provider().list(actor(data));
            std::string out = "{\"notifications\":[";
            bool first = true;
            for (const Notification& item : list.items)
            {
                if (!first)
                    out += ',';
                first = false;
                out += toJson(item);
            }
            return out + "],\"unreadCount\":" +
                   std::to_string(list.unreadCount) + "}";
        });

    handler.registerAction(
        "get_notification_count",
        [provider, actor](const json::Value& data) -> std::string
        {
            return "{\"unreadCount\":" +
                   std::to_string(provider().unreadCount(actor(data))) + "}";
        });

    handler.registerAction(
        "mark_notification_read",
        [provider, actor](const json::Value& data) -> std::string
        {
            const bool exists =
                provider().markRead(actor(data), notificationId(data));
            if (!exists)
                throw NotFoundError("Notification not found.");
            return "{\"marked\":true}";
        });

    handler.registerAction(
        "mark_all_notifications_read",
        [provider, actor](const json::Value& data) -> std::string
        {
            return "{\"markedCount\":" +
                   std::to_string(provider().markAllRead(actor(data))) + "}";
        });
}
