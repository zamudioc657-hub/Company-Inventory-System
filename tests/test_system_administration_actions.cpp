#include <doctest/doctest.h>

#include "desktop/Json.h"
#include "desktop/MessageHandler.h"
#include "desktop/SystemAdministrationActions.h"
#include "application/SystemAdministrationService.h"

namespace
{
    class FakeHealthRepository final : public IDatabaseHealthRepository
    {
    public:
        SystemHealth check() override
        {
            return {"inventory_db", "MariaDB 11.4", "2026-12-04 08:00:00", 8};
        }
    };

    class FakeBackupRepository final : public IBackupRepository
    {
    public:
        std::string restoredFile;
        std::string confirmation;

        std::vector<BackupInfo> listBackups() override
        {
            return {{"inventory_db_20261204_080000_1_100_0.sql", 2048,
                     "2026-12-04 08:00:00"}};
        }

        std::string createBackup() override
        {
            return "inventory_db_20261204_080000_1_100_0.sql";
        }

        void restoreBackup(const std::string& fileName,
                           const std::string& restoreConfirmation) override
        {
            restoredFile = fileName;
            confirmation = restoreConfirmation;
        }
    };
}

TEST_CASE("system health action returns database diagnostics")
{
    FakeHealthRepository repository;
    FakeBackupRepository backups;
    SystemAdministrationService service(repository, backups);
    MessageHandler handler;
    registerSystemAdministrationActions(
        handler, [&]() -> SystemAdministrationService& { return service; },
        [] { return std::vector<std::string>{}; });

    const auto response = json::parse(
        handler.handle(R"({"id":"1","action":"get_system_health"})"));
    REQUIRE(response);
    REQUIRE(response->find("ok"));
    CHECK(response->find("ok")->boolean);
    const json::Value* data = response->find("data");
    REQUIRE(data);
    CHECK(data->getString("databaseName") == "inventory_db");
    CHECK(data->getString("serverVersion") == "MariaDB 11.4");
    CHECK(data->getString("checkedAt") == "2026-12-04 08:00:00");
    CHECK(data->find("tableCount")->number == 8);
}

TEST_CASE("backup actions expose files and require explicit restore input")
{
    FakeHealthRepository health;
    FakeBackupRepository backups;
    SystemAdministrationService service(health, backups);
    MessageHandler handler;
    registerSystemAdministrationActions(
        handler, [&]() -> SystemAdministrationService& { return service; },
        [] { return std::vector<std::string>{}; });

    const auto listed = json::parse(
        handler.handle(R"({"id":"1","action":"list_backups"})"));
    REQUIRE(listed);
    REQUIRE(listed->find("ok")->boolean);
    const json::Value* entries = listed->find("data")->find("backups");
    REQUIRE(entries);
    REQUIRE(entries->array.size() == 1);
    CHECK(entries->array.front().getString("fileName") ==
          "inventory_db_20261204_080000_1_100_0.sql");
    CHECK(entries->array.front().find("sizeBytes")->number == 2048);

    const auto missingConfirmation = json::parse(handler.handle(
        R"({"id":"2","action":"restore_backup","data":{"fileName":"db.sql"}})"));
    REQUIRE(missingConfirmation);
    CHECK_FALSE(missingConfirmation->find("ok")->boolean);

    const auto restored = json::parse(handler.handle(
        R"({"id":"3","action":"restore_backup","data":{"fileName":"inventory_db_20261204_080000_1_100_0.sql","confirmation":"RESTORE inventory_db"}})"));
    REQUIRE(restored);
    CHECK(restored->find("ok")->boolean);
    CHECK(backups.restoredFile == "inventory_db_20261204_080000_1_100_0.sql");
    CHECK(backups.confirmation == "RESTORE inventory_db");
}

TEST_CASE("recent application error action returns only provider entries")
{
    FakeHealthRepository health;
    FakeBackupRepository backups;
    SystemAdministrationService service(health, backups);
    MessageHandler handler;
    registerSystemAdministrationActions(
        handler, [&]() -> SystemAdministrationService& { return service; },
        [] { return std::vector<std::string>{"action_failed action=login"}; });

    const auto response = json::parse(handler.handle(
        R"({"id":"1","action":"get_recent_application_errors"})"));
    REQUIRE(response);
    REQUIRE(response->find("ok")->boolean);
    const json::Value* errors = response->find("data")->find("errors");
    REQUIRE(errors);
    REQUIRE(errors->array.size() == 1);
    CHECK(errors->array.front().string == "action_failed action=login");
}
