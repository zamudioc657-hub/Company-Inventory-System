#pragma once

#include <map>
#include <string>

#include "../db/Database.h"

class SettingsRepository {
public:
    explicit SettingsRepository(Database& db) : db_(db) {}

    std::map<std::string, std::string> all();
    std::string get(const std::string& key, const std::string& fallback = "");
    void set(const std::string& key, const std::string& value, const std::string& now);

private:
    Database& db_;
};
