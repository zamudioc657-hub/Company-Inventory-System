#pragma once

#include "../config/AppConfig.h"
#include "../core/Json.h"
#include "../db/Database.h"
#include "../repositories/SettingsRepository.h"

class SettingsService {
public:
    SettingsService(SettingsRepository& repo, AppConfig& config, Database& db) : repo_(repo), config_(config), db_(db) {}

    Json company();                       // receipt / company settings
    Json updateCompany(const Json& body);
    Json updateLogo(const Json& body);  // { data: base64 picture, or "" to remove }

    // Database connection settings (config/database.ini). The password is never sent back.
    Json databaseInfo();
    Json testConnection(const Json& body);
    Json saveConnection(const Json& body);

    Json appInfo();                       // what the login screen and the banner need

private:
    DatabaseConfig readConnection(const Json& body);

    SettingsRepository& repo_;
    AppConfig& config_;
    Database& db_;
};
