#include "desktop/Actions.h"

#include <chrono>
#include <stdexcept>
#include <utility>

#ifndef APP_VERSION
#define APP_VERSION "0.1.0"
#endif

namespace
{
    const auto kApplicationStartedAt = std::chrono::steady_clock::now();
}

void registerActionAliases(MessageHandler& handler)
{
    // alias -> existing canonical action. Only names that map onto behaviour
    // that already exists are listed; there is deliberately no alias for
    // assignments.update, records.status.update or reports.export until those
    // actions are implemented.
    static const std::pair<const char*, const char*> kAliases[] = {
        {"users.list", "get_users"},
        {"users.create", "create_user"},
        {"users.update", "update_user"},
        {"users.disable", "deactivate_user"},
        {"users.enable", "activate_user"},
        {"roles.list", "get_role_permissions"},
        {"roles.permissions.get", "get_role_permissions"},
        {"roles.permissions.update", "set_role_permissions"},
        {"assignments.list", "list_assignments"},
        {"assignments.create", "create_assignment"},
        {"assignments.review", "review_stock_count"},
        {"assignments.complete", "complete_assignment"},
        {"records.search", "search_staff_records"},
        {"records.details", "get_staff_record"},
        {"reports.generate", "get_report"},
    };
    for (const auto& [alias, action] : kAliases)
        handler.registerAlias(alias, action);
}

void registerActions(MessageHandler& handler)
{
    handler.registerAction(
        "test_message",
        [](const json::Value& data) -> std::string
        {
            auto text = data.getString("message");
            if (!text)
                throw std::runtime_error("'message' is required.");

            return "{\"reply\":" +
                   json::quote("Native host received: " + *text) + "}";
        });

    handler.registerAction(
        "get_app_info",
        [](const json::Value&) -> std::string
        {
            return std::string("{\"name\":") +
                   json::quote("Company Inventory System") +
                   ",\"version\":" + json::quote(APP_VERSION) +
                   ",\"uptimeSeconds\":" +
                   std::to_string(std::chrono::duration_cast<
                       std::chrono::seconds>(
                       std::chrono::steady_clock::now() -
                       kApplicationStartedAt).count()) +
                   ",\"status\":" + json::quote("development") + "}";
        });
}
