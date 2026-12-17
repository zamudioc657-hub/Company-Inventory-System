#include <cstdlib>
#include <iostream>
#include <string>

#include "app/Application.h"
#include "core/Util.h"

static void printUsage() {
    std::cout << "El Paso Firing Range Inventory System\n\n"
              << "  epfr_inventory [options]\n\n"
              << "  --root <folder>   folder that contains web/, database/ and config/\n"
              << "  --port <number>   override the port from config/database.ini\n"
              << "  --no-window       do not open the application window\n"
              << "  --reset-demo      delete the SQLite demo database and build it again\n"
              << "  --help            show this text\n";
}

int main(int argc, char** argv) {
    StartupOptions opts;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            printUsage();
            return 0;
        } else if (a == "--no-window") {
            opts.openWindow = false;
        } else if (a == "--reset-demo") {
            opts.resetDemo = true;
        } else if (a == "--root" && i + 1 < argc) {
            opts.rootDir = argv[++i];
        } else if (a == "--port" && i + 1 < argc) {
            opts.port = static_cast<int>(util::parseInt(argv[++i], 0));
        } else {
            std::cerr << "Unknown option: " << a << "\n\n";
            printUsage();
            return 1;
        }
    }
    return runApplication(opts);
}
