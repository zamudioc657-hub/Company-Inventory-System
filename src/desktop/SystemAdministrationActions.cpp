#include "desktop/SystemAdministrationActions.h"

#include <string>

#include "application/SystemAdministrationService.h"
#include "application/ServiceErrors.h"
#include "desktop/Json.h"
#include "desktop/MessageHandler.h"

namespace
{
    std::string requiredString(const json::Value& data, const char* key,
                               const char* label)
    {
        const auto value = data.getString(key);
        if (!value || value->empty())
            throw ValidationError(std::string(label) + " is required.");
        return *value;
    }
}

void registerSystemAdministrationActions(
    MessageHandler& handler, SystemAdministrationServiceProvider provider,
    ApplicationErrorProvider errorProvider)
{
    handler.registerAction(
        "get_recent_application_errors",
        [errorProvider](const json::Value&) -> std::string
        {
            const std::vector<std::string> errors = errorProvider();
            std::string response = "{\"errors\":[";
            bool first = true;
            for (const std::string& error : errors)
            {
                if (!first)
                    response += ',';
                first = false;
                response += json::quote(error);
            }
            return response + "]}";
        });

    handler.registerAction(
        "get_system_health",
        [provider](const json::Value&) -> std::string
        {
            const SystemHealth health =
                provider().getDatabaseHealth();
            return "{\"databaseName\":" + json::quote(health.databaseName) +
                   ",\"serverVersion\":" +
                   json::quote(health.serverVersion) +
                   ",\"checkedAt\":" + json::quote(health.checkedAt) +
                   ",\"tableCount\":" +
                   std::to_string(health.tableCount) + "}";
        });

    handler.registerAction(
        "list_backups",
        [provider](const json::Value&) -> std::string
        {
            std::string response = "{\"backups\":[";
            bool first = true;
            for (const BackupInfo& backup : provider().listBackups())
            {
                if (!first)
                    response += ',';
                first = false;
                response += "{\"fileName\":" + json::quote(backup.fileName) +
                            ",\"sizeBytes\":" +
                            std::to_string(backup.sizeBytes) +
                            ",\"createdAt\":" +
                            json::quote(backup.createdAt) + "}";
            }
            return response + "]}";
        });

    handler.registerAction(
        "create_backup",
        [provider](const json::Value&) -> std::string
        {
            const std::string fileName = provider().createBackup();
            return "{\"fileName\":" + json::quote(fileName) + "}";
        });

    handler.registerAction(
        "restore_backup",
        [provider](const json::Value& data) -> std::string
        {
            const std::string fileName =
                requiredString(data, "fileName", "Backup file");
            const std::string confirmation =
                requiredString(data, "confirmation", "Restore confirmation");
            provider().restoreBackup(fileName, confirmation);
            return "{\"restored\":true,\"fileName\":" +
                   json::quote(fileName) + "}";
        });
}
