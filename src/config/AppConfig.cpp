#include "AppConfig.h"

#include <cstdlib>
#include <filesystem>
#include <sstream>

#include "../core/Util.h"

namespace {

bool toBool(const std::string& v, bool fallback) {
    std::string s = util::toLower(util::trim(v));
    if (s == "1" || s == "true" || s == "yes" || s == "on") return true;
    if (s == "0" || s == "false" || s == "no" || s == "off") return false;
    return fallback;
}

}  // namespace

std::string AppConfig::configPath() const { return resolvePath("config/database.ini"); }

std::string AppConfig::resolvePath(const std::string& relative) const {
    std::filesystem::path p = std::filesystem::u8path(relative);
    if (p.is_absolute()) return relative;
    return (std::filesystem::u8path(rootDir) / p).u8string();
}

AppConfig AppConfig::load(const std::string& rootDir) {
    AppConfig cfg;
    cfg.rootDir = rootDir;

    bool ok = false;
    std::string text = util::readFile(cfg.configPath(), &ok);
    if (ok) {
        std::istringstream in(text);
        std::string line, section;
        while (std::getline(in, line)) {
            line = util::trim(line);
            if (line.empty() || line[0] == ';' || line[0] == '#') continue;
            if (line.front() == '[' && line.back() == ']') {
                section = util::toLower(line.substr(1, line.size() - 2));
                continue;
            }
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = util::toLower(util::trim(line.substr(0, eq)));
            std::string val = util::trim(line.substr(eq + 1));

            if (section == "database") {
                if (key == "driver") cfg.db.driver = util::toLower(val);
                else if (key == "sqlite_path") cfg.db.sqlitePath = val;
                else if (key == "host") cfg.db.host = val;
                else if (key == "port") cfg.db.port = static_cast<int>(util::parseInt(val, 3306));
                else if (key == "user") cfg.db.user = val;
                else if (key == "password") cfg.db.password = val;
                else if (key == "name") cfg.db.name = val;
                else if (key == "seed_demo_when_empty") cfg.db.seedDemoWhenEmpty = toBool(val, true);
            } else if (section == "server") {
                if (key == "port") cfg.server.port = static_cast<int>(util::parseInt(val, 8765));
                else if (key == "open_window") cfg.server.openWindow = toBool(val, true);
            }
        }
    }

    // Lets IT keep the password out of the ini file if they prefer.
    if (const char* envPw = std::getenv("EPFR_DB_PASSWORD")) cfg.db.password = envPw;
    return cfg;
}

bool AppConfig::save() const {
    std::ostringstream out;
    out << "; El Paso Firing Range - Inventory System\n"
        << "; Connection settings. Restart the application after changing this file.\n"
        << "; The password can also be supplied through the EPFR_DB_PASSWORD environment variable.\n\n"
        << "[database]\n"
        << "; driver = sqlite  -> local demo database file (not MySQL)\n"
        << "; driver = mysql   -> MySQL / MariaDB server managed with HeidiSQL\n"
        << "driver = " << db.driver << "\n"
        << "sqlite_path = " << db.sqlitePath << "\n"
        << "host = " << db.host << "\n"
        << "port = " << db.port << "\n"
        << "user = " << db.user << "\n"
        << "password = " << db.password << "\n"
        << "name = " << db.name << "\n"
        << "seed_demo_when_empty = " << (db.seedDemoWhenEmpty ? "true" : "false") << "\n\n"
        << "[server]\n"
        << "port = " << server.port << "\n"
        << "open_window = " << (server.openWindow ? "true" : "false") << "\n";
    return util::writeFile(configPath(), out.str());
}
