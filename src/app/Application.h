#pragma once

#include <string>

struct StartupOptions {
    std::string rootDir;      // empty = find it automatically
    int port = 0;             // 0 = use the config file
    bool openWindow = true;
    bool resetDemo = false;   // wipe and rebuild the SQLite demo file
};

// Returns the process exit code.
int runApplication(const StartupOptions& options);

// Opens the app window (Edge app mode on Windows, default browser elsewhere).
void openAppWindow(const std::string& url);
