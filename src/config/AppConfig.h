#pragma once

#include <string>

struct DatabaseConfig {
    std::string driver = "sqlite";  // "sqlite" (demo) or "mysql"
    std::string sqlitePath = "data/epfr_demo.db";
    std::string host = "127.0.0.1";
    int port = 3306;
    std::string user = "epfr_app";
    std::string password;
    std::string name = "epfr_inventory";
    bool seedDemoWhenEmpty = true;
};

struct ServerConfig {
    int port = 8765;
    bool openWindow = true;
};

class AppConfig {
public:
    // rootDir is the folder that holds web/, database/ and config/
    static AppConfig load(const std::string& rootDir);
    bool save() const;

    std::string configPath() const;
    std::string resolvePath(const std::string& relative) const;

    std::string rootDir;
    DatabaseConfig db;
    ServerConfig server;
};
