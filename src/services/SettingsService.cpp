#include "SettingsService.h"

#include "../core/Errors.h"
#include "../core/Util.h"
#include "../db/DatabaseFactory.h"
#include "UploadService.h"
#include "Validation.h"

namespace {

struct SettingField {
    const char* key;
    const char* label;
    size_t maxLen;
    bool required;
};

const SettingField kFields[] = {
    {"company_name", "Company name", 100, true},
    {"company_address", "Company address", 200, false},
    {"company_phone", "Phone number", 40, false},
    {"company_email", "Email", 100, false},
    {"company_website", "Website", 100, false},
    {"tax_id", "Tax ID", 40, false},
    {"currency_symbol", "Currency symbol", 4, true},
    {"receipt_footer", "Receipt thank-you message", 200, false},
    {"receipt_prefix", "Receipt number prefix", 8, true},
    {"transaction_prefix", "Transaction ID prefix", 8, true},
};

}  // namespace

Json SettingsService::company() {
    auto all = repo_.all();
    Json j = Json::object();
    for (const auto& f : kFields) j[f.key] = all.count(f.key) ? all[f.key] : "";
    j["company_logo"] = all.count("company_logo") ? all["company_logo"] : "";
    return j;
}

Json SettingsService::updateCompany(const Json& body) {
    std::string now = util::nowTimestamp();
    // validate everything first so a bad field does not leave a half-saved form
    std::map<std::string, std::string> clean;
    for (const auto& f : kFields) {
        if (!body.has(f.key)) continue;
        std::string v = validate::text(body, f.key, f.label, f.maxLen, f.required);
        if ((std::string(f.key) == "receipt_prefix" || std::string(f.key) == "transaction_prefix") &&
            !validate::simpleToken(v))
            throw badRequest(std::string(f.label) + " may only contain letters, numbers and dashes.");
        clean[f.key] = v;
    }
    for (const auto& kv : clean) repo_.set(kv.first, kv.second, now);
    return company();
}

Json SettingsService::updateLogo(const Json& body) {
    std::string data = body.at("data").str();  // empty = back to the default logo
    repo_.set("company_logo", data.empty() ? "" : uploads::saveImage(config_, data), util::nowTimestamp());
    return company();
}

Json SettingsService::appInfo() {
    Json j = Json::object();
    j["driver"] = db_.driverName();
    // Also served before login. Keep connection details out of this response.
    j["database"] = db_.driverName() == "sqlite" ? "SQLite" : "MySQL/MariaDB";
    j["demo_database"] = db_.driverName() == "sqlite";
    j["demo_data"] = repo_.get("demo_data", "false") == "true";
    j["company_name"] = repo_.get("company_name", "El Paso Firing Range");
    j["company_logo"] = repo_.get("company_logo", "");
    j["currency_symbol"] = repo_.get("currency_symbol", "$");
    return j;
}

Json SettingsService::databaseInfo() {
    const DatabaseConfig& c = config_.db;
    Json j = Json::object();
    j["active_driver"] = db_.driverName();
    j["active_description"] = db_.description();
    j["mysql_driver_available"] = dbfactory::mysqlSupportCompiledIn();
    j["config_file"] = config_.configPath();
    j["driver"] = c.driver;
    j["sqlite_path"] = c.sqlitePath;
    j["host"] = c.host;
    j["port"] = c.port;
    j["user"] = c.user;
    j["name"] = c.name;
    j["password_set"] = !c.password.empty();
    return j;
}

DatabaseConfig SettingsService::readConnection(const Json& body) {
    DatabaseConfig c = config_.db;
    std::string driver = util::toLower(body.at("driver").str(c.driver));
    if (driver != "sqlite" && driver != "mysql") throw badRequest("Driver must be sqlite or mysql.");
    c.driver = driver;
    c.host = validate::text(body, "host", "Host", 120, driver == "mysql");
    c.port = static_cast<int>(validate::whole(body, "port", "Port", 1, 65535, false, 3306));
    c.user = validate::text(body, "user", "User", 80, driver == "mysql");
    c.name = validate::text(body, "name", "Database name", 80, driver == "mysql");
    // an empty password box means "keep the current one"
    std::string pw = body.at("password").str();
    if (driver == "mysql" && c.host != "127.0.0.1" && c.host != "localhost")
        throw badRequest("Use the local MariaDB server.");
    if (pw.empty() && (c.host != config_.db.host || c.port != config_.db.port || c.user != config_.db.user))
        throw badRequest("Enter a password for the new connection.");
    if (!pw.empty()) c.password = pw;
    return c;
}

Json SettingsService::testConnection(const Json& body) {
    DatabaseConfig c = readConnection(body);
    Json out = Json::object();
    if (c.driver == "sqlite") {
        out["ok"] = true;
        out["message"] = "SQLite demo database selected. No server connection is needed.";
        return out;
    }
    try {
        auto db = dbfactory::open(c, config_);
        if (!dbfactory::schemaPresent(*db)) {
            out["ok"] = false;
            out["message"] = "Connected to the server, but the El Paso tables were not found. "
                             "Import database/mysql/01_schema.sql with HeidiSQL first.";
        } else {
            out["ok"] = true;
            out["message"] = "Connection successful. " + db->description();
        }
    } catch (const DbError& e) {
        out["ok"] = false;
        out["message"] = "Connection failed. Check the local database settings.";
    }
    return out;
}

Json SettingsService::saveConnection(const Json& body) {
    DatabaseConfig c = readConnection(body);
    if (c.driver == "mysql" && !dbfactory::mysqlSupportCompiledIn())
        throw badRequest("This build has no MySQL driver, so MySQL cannot be selected yet. See the README.");
    config_.db = c;
    if (!config_.save()) throw AppError(500, "Could not write config/database.ini. Check the folder permissions.");
    Json out = Json::object();
    out["saved"] = true;
    out["message"] = "Saved. Close and reopen the application for the new connection to take effect.";
    return out;
}
