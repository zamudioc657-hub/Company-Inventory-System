#include "desktop/SystemSettingsActions.h"

#include <cmath>
#include <limits>

#include "application/SystemSettingsService.h"
#include "application/ServiceErrors.h"
#include "desktop/Json.h"
#include "desktop/MessageHandler.h"

void registerSystemSettingsActions(
    MessageHandler& handler, SystemSettingsServiceProvider provider)
{
    handler.registerAction(
        "get_system_settings",
        [provider](const json::Value&) -> std::string
        {
            const SystemSettings settings = provider().getSettings();
            return "{\"companyName\":" + json::quote(settings.companyName) +
                   ",\"dateFormat\":" + json::quote(settings.dateFormat) +
                   ",\"timeFormat\":" + json::quote(settings.timeFormat) +
                   ",\"reportingPeriod\":" +
                   json::quote(settings.reportingPeriod) +
                   ",\"theme\":" + json::quote(settings.theme) +
                   ",\"pageSize\":" + std::to_string(settings.pageSize) + "}";
        });

    handler.registerAction(
        "update_system_settings",
        [provider](const json::Value& data) -> std::string
        {
            const auto companyName = data.getString("companyName");
            if (!companyName)
                throw ValidationError("Company name is required.");
            provider().updateCompanyName(*companyName);
            return "{\"saved\":true,\"companyName\":" +
                   json::quote(provider().getSettings().companyName) + "}";
        });

    handler.registerAction(
        "update_system_preferences",
        [provider](const json::Value& data) -> std::string
        {
            SystemSettings settings;
            const auto dateFormat = data.getString("dateFormat");
            const auto timeFormat = data.getString("timeFormat");
            const auto reportingPeriod = data.getString("reportingPeriod");
            const auto theme = data.getString("theme");
            const json::Value* pageSize = data.find("pageSize");
            if (!dateFormat || !timeFormat || !reportingPeriod || !theme ||
                !pageSize || pageSize->type != json::Value::Type::Number ||
                !std::isfinite(pageSize->number) ||
                pageSize->number != std::floor(pageSize->number) ||
                pageSize->number < 10 || pageSize->number > 100)
                throw ValidationError("Invalid system preferences.");
            settings.dateFormat = *dateFormat;
            settings.timeFormat = *timeFormat;
            settings.reportingPeriod = *reportingPeriod;
            settings.theme = *theme;
            settings.pageSize = static_cast<int>(pageSize->number);
            provider().updatePreferences(settings);
            return "{\"saved\":true}";
        });
}
