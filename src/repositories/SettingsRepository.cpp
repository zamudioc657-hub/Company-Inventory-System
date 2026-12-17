#include "SettingsRepository.h"

std::map<std::string, std::string> SettingsRepository::all() {
    std::map<std::string, std::string> out;
    for (const auto& r : db_.query("SELECT setting_key, setting_value FROM system_settings"))
        out[r.str("setting_key")] = r.str("setting_value");
    return out;
}

std::string SettingsRepository::get(const std::string& key, const std::string& fallback) {
    auto row = db_.queryOne("SELECT setting_value FROM system_settings WHERE setting_key = ?", {key});
    return row ? row->str("setting_value") : fallback;
}

void SettingsRepository::set(const std::string& key, const std::string& value, const std::string& now) {
    bool exists = db_.scalarInt("SELECT COUNT(*) AS v FROM system_settings WHERE setting_key = ?", {key}) > 0;
    if (exists)
        db_.execute("UPDATE system_settings SET setting_value = ?, updated_at = ? WHERE setting_key = ?",
                    {value, now, key});
    else
        db_.execute("INSERT INTO system_settings (setting_key, setting_value, updated_at) VALUES (?, ?, ?)",
                    {key, value, now});
}
