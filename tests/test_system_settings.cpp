#include <doctest/doctest.h>

#include <filesystem>
#include <chrono>
#include <fstream>
#include <iterator>

#include "application/ApplicationLogger.h"
#include "application/ServiceErrors.h"
#include "application/SystemSettingsService.h"
#include "data/FileSystemSettingsRepository.h"
#include "desktop/Json.h"
#include "desktop/MessageHandler.h"
#include "desktop/SystemSettingsActions.h"

namespace
{
    std::filesystem::path uniqueTestDirectory(const char* name)
    {
        const auto stamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        return std::filesystem::temp_directory_path() /
               (std::string(name) + std::to_string(stamp));
    }

    class FakeSettingsRepository final : public ISystemSettingsRepository
    {
    public:
        SystemSettings settings;

        SystemSettings load() override { return settings; }
        void save(const SystemSettings& value) override { settings = value; }
    };
}

TEST_CASE("system settings normalize and persist company display names")
{
    FakeSettingsRepository repository;
    SystemSettingsService service(repository);

    service.updateCompanyName("  Northwind Office  ");

    CHECK(repository.settings.companyName == "Northwind Office");
    CHECK(service.getSettings().companyName == "Northwind Office");
}

TEST_CASE("system settings reject empty, multiline, and overlong company names")
{
    FakeSettingsRepository repository;
    SystemSettingsService service(repository);

    CHECK_THROWS_AS(service.updateCompanyName(" \t "), ValidationError);
    CHECK_THROWS_AS(service.updateCompanyName("first\nsecond"),
                    ValidationError);
    CHECK_THROWS_AS(service.updateCompanyName(std::string(101, 'x')),
                    ValidationError);
    CHECK(repository.settings.companyName == "Company Inventory System");
}

TEST_CASE("system settings actions return the value saved")
{
    FakeSettingsRepository repository;
    SystemSettingsService service(repository);
    MessageHandler handler;
    registerSystemSettingsActions(
        handler, [&]() -> SystemSettingsService& { return service; });

    const auto response = json::parse(handler.handle(
        R"({"id":"1","action":"update_system_settings","data":{"companyName":"Acme"}})"));
    REQUIRE(response);
    REQUIRE(response->find("ok")->boolean);
    CHECK(response->find("data")->getString("companyName") == "Acme");
}

TEST_CASE("system settings persist across repository instances")
{
    const std::filesystem::path directory =
        uniqueTestDirectory("CompanyInventorySystemSettingsTests");
    const std::filesystem::path settingsPath = directory / "settings.txt";
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    REQUIRE_FALSE(error);

    FileSystemSettingsRepository first(settingsPath);
    first.save({"Contoso"});
    FileSystemSettingsRepository second(settingsPath);
    CHECK(second.load().companyName == "Contoso");

    std::filesystem::remove_all(directory, error);
    CHECK_FALSE(error);
}

TEST_CASE("application logger writes safe diagnostic events")
{
    const std::filesystem::path directory =
        uniqueTestDirectory("CompanyInventorySystemLoggerTests");
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    REQUIRE_FALSE(error);

    const std::filesystem::path logPath = directory / "application.log";
    ApplicationLogger logger(logPath);
    logger.write("action_failed action=get_system_health");
    logger.write("application_started");
    logger.write("audit_write_failed action=update_user");

    std::ifstream input(logPath, std::ios::binary);
    REQUIRE(input);
    const std::string contents{std::istreambuf_iterator<char>(input),
                               std::istreambuf_iterator<char>()};
    CHECK(contents.find("action_failed action=get_system_health") !=
          std::string::npos);
    const auto recent = logger.recentErrors(10);
    REQUIRE(recent.size() == 2);
    CHECK(recent[0].find("audit_write_failed action=update_user") !=
          std::string::npos);
    CHECK(recent[1].find("action_failed action=get_system_health") !=
          std::string::npos);

    input.close();
    std::filesystem::remove_all(directory, error);
    CHECK_FALSE(error);
}
