#include <cstdlib>
#include <filesystem>

#include "Application.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

void openAppWindow(const std::string& url) {
#ifdef _WIN32
    // Edge ships with Windows 10/11. "--app" gives a clean window without tabs or an address bar.
    // --kiosk-printing sends "Print" straight to the default Windows printer. It only takes effect in
    // a browser process of its own, hence the separate profile folder.
    std::string args = "--app=" + url + " --window-size=1360,860 --kiosk-printing --no-first-run";
    if (const char* local = std::getenv("LOCALAPPDATA")) {
        std::string profile = std::string(local) + "\\EPFR\\window";
        // The browser remembers the last printer used and silent printing would keep using it. Forgetting the
        // app window's own preferences makes receipts follow the Windows default printer again.
        std::error_code ignored;
        std::filesystem::remove(std::filesystem::u8path(profile + "\\Default\\Preferences"), ignored);
        args += " \"--user-data-dir=" + profile + "\"";
    }
    HINSTANCE r = ShellExecuteA(nullptr, "open", "msedge", args.c_str(), nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(r) <= 32) ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::string cmd = "open '" + url + "' >/dev/null 2>&1 &";
    std::system(cmd.c_str());
#else
    std::string cmd = "xdg-open '" + url + "' >/dev/null 2>&1 &";
    std::system(cmd.c_str());
#endif
}
