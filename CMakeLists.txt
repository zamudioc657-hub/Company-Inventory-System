
cmake_minimum_required(VERSION 3.27)

project(CompanyInventorySystem LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Path to the extracted Microsoft.Web.WebView2 NuGet package.
# Configure with: cmake -S . -B build -DWEBVIEW2_PACKAGE="<path>"
# (the WEBVIEW2_PACKAGE environment variable is used as a fallback)
set(WEBVIEW2_PACKAGE "" CACHE PATH "Path to the WebView2 SDK package")

if(NOT WEBVIEW2_PACKAGE AND DEFINED ENV{WEBVIEW2_PACKAGE})
    set(WEBVIEW2_PACKAGE "$ENV{WEBVIEW2_PACKAGE}" CACHE PATH
        "Path to the WebView2 SDK package" FORCE)
endif()

if(NOT EXISTS "${WEBVIEW2_PACKAGE}/build/native/include/WebView2.h")
    message(FATAL_ERROR
        "WebView2 SDK not found. Set WEBVIEW2_PACKAGE, e.g. "
        "-DWEBVIEW2_PACKAGE=C:/path/to/Microsoft.Web.WebView2.1.0.4370.26")
endif()

set(WEBVIEW2_INCLUDE_DIR
    "${WEBVIEW2_PACKAGE}/build/native/include"
)

set(WEBVIEW2_LIB_DIR
    "${WEBVIEW2_PACKAGE}/build/native/x64"
)

set(WEBVIEW2_LOADER_LIB
    "${WEBVIEW2_LIB_DIR}/WebView2Loader.dll.lib"
)

set(WEBVIEW2_LOADER_DLL
    "${WEBVIEW2_LIB_DIR}/WebView2Loader.dll"
)

if(NOT EXISTS "${WEBVIEW2_INCLUDE_DIR}/WebView2.h")
    message(FATAL_ERROR "WebView2.h was not found. Check WEBVIEW2_PACKAGE.")
endif()

if(NOT EXISTS "${WEBVIEW2_LOADER_LIB}")
    message(FATAL_ERROR "WebView2Loader.lib was not found.")
endif()

if(NOT EXISTS "${WEBVIEW2_LOADER_DLL}")
    message(FATAL_ERROR "WebView2Loader.dll was not found.")
endif()

# Platform-independent bridge code (JSON, message dispatch, actions).
# Shared by the application and the unit tests.
add_library(desktop_core STATIC
    src/desktop/Json.cpp
    src/desktop/MessageHandler.cpp
    src/desktop/Actions.cpp
    src/desktop/ProductActions.cpp
    src/application/ProductService.cpp
    src/desktop/CategoryActions.cpp
    src/application/CategoryService.cpp
    src/desktop/SupplierActions.cpp
    src/application/SupplierService.cpp
    src/desktop/StockMovementActions.cpp
    src/application/StockMovementService.cpp
    src/desktop/PurchaseOrderActions.cpp
    src/application/PurchaseOrderService.cpp
    src/desktop/AuthenticationActions.cpp
    src/application/AuthenticationService.cpp
    src/desktop/UserManagementActions.cpp
    src/application/UserManagementService.cpp
    src/application/PasswordHasher.cpp
    src/application/ApplicationLogger.cpp
    src/data/FileSystemSettingsRepository.cpp
    src/application/SystemSettingsService.cpp
    src/desktop/SystemSettingsActions.cpp
    src/desktop/AuditActions.cpp
    src/application/AuditService.cpp
    src/desktop/SystemAdministrationActions.cpp
    src/application/SystemAdministrationService.cpp
    src/desktop/DashboardActions.cpp
    src/application/DashboardService.cpp
    src/desktop/ReportActions.cpp
    src/application/ReportService.cpp
    src/desktop/AssignmentActions.cpp
    src/application/AssignmentService.cpp
    src/desktop/FirearmActions.cpp
    src/application/FirearmService.cpp
    src/application/CustomerService.cpp
    src/desktop/CustomerActions.cpp
    src/desktop/NotificationActions.cpp
    src/application/NotificationService.cpp
)

target_include_directories(desktop_core PUBLIC
    "${CMAKE_SOURCE_DIR}/include"
)

target_compile_definitions(desktop_core PUBLIC
    APP_VERSION="0.1.0"
)
target_link_libraries(desktop_core PUBLIC bcrypt)

add_executable(InventoryPrototype WIN32
    src/main.cpp
)

target_include_directories(InventoryPrototype PRIVATE
    "${WEBVIEW2_INCLUDE_DIR}"
)

target_link_libraries(InventoryPrototype PRIVATE
    desktop_core
    "${WEBVIEW2_LOADER_LIB}"
)

# MariaDB Connector/C++ (optional: the data layer is built only if found).
# Override with -DMARIADB_CPP_DIR="<install dir>".
set(MARIADB_CPP_DIR
    "C:/Program Files/MariaDB/MariaDB C++ Connector 64-bit"
    CACHE PATH "MariaDB Connector/C++ install directory")

if(EXISTS "${MARIADB_CPP_DIR}/include/mariadb/conncpp.hpp" AND
   EXISTS "${MARIADB_CPP_DIR}/mariadbcpp.lib")
    add_library(data_access STATIC
        src/data/DatabaseConnection.cpp
        src/data/ProductRepository.cpp
        src/data/CategoryRepository.cpp
        src/data/SupplierRepository.cpp
        src/data/StockMovementRepository.cpp
        src/data/PurchaseOrderRepository.cpp
        src/data/DashboardRepository.cpp
        src/data/UserRepository.cpp
        src/data/ReportRepository.cpp
        src/data/AuditRepository.cpp
        src/data/DatabaseHealthRepository.cpp
        src/data/DatabaseBackupRepository.cpp
        src/data/AssignmentRepository.cpp
        src/data/NotificationRepository.cpp
        src/data/FirearmRepository.cpp
        src/data/CustomerRepository.cpp
    )
    target_include_directories(data_access PUBLIC
        "${CMAKE_SOURCE_DIR}/include"
        "${MARIADB_CPP_DIR}/include"
    )
    target_link_libraries(data_access PUBLIC
        "${MARIADB_CPP_DIR}/mariadbcpp.lib"
        advapi32
    )

    # The application reads products from MariaDB through the data layer.
    target_link_libraries(InventoryPrototype PRIVATE data_access)
    add_custom_command(TARGET InventoryPrototype POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MARIADB_CPP_DIR}/mariadbcpp.dll"
            "$<TARGET_FILE_DIR:InventoryPrototype>"
    )

    add_executable(db_test src/db_test.cpp)
    target_link_libraries(db_test PRIVATE data_access)
    add_custom_command(TARGET db_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MARIADB_CPP_DIR}/mariadbcpp.dll"
            "$<TARGET_FILE_DIR:db_test>"
    )

    add_executable(provision_admin src/provision_admin.cpp)
    target_link_libraries(provision_admin PRIVATE desktop_core data_access)
    add_custom_command(TARGET provision_admin POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MARIADB_CPP_DIR}/mariadbcpp.dll"
            "$<TARGET_FILE_DIR:provision_admin>"
    )
else()
    message(FATAL_ERROR "MariaDB Connector/C++ not found. "
                        "Set -DMARIADB_CPP_DIR=<install dir>.")
endif()

# Unit tests: cmake --build <dir> --config Release --target unit_tests
#             ctest --test-dir <dir> -C Release
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

target_compile_definitions(InventoryPrototype PRIVATE
    UNICODE
    _UNICODE
)

add_custom_command(TARGET InventoryPrototype POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${WEBVIEW2_LOADER_DLL}"
        "$<TARGET_FILE_DIR:InventoryPrototype>"
)

add_custom_command(TARGET InventoryPrototype POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/frontend"
        "$<TARGET_FILE_DIR:InventoryPrototype>/frontend"
)
