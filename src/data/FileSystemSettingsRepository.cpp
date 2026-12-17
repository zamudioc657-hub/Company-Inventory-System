#include "data/FileSystemSettingsRepository.h"

#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

#include <windows.h>

namespace
{
    constexpr char kDefaultCompanyName[] = "Company Inventory System";

    [[noreturn]] void throwFileError(const char* operation, DWORD error)
    {
        throw std::runtime_error(
            std::string(operation) + " failed (Windows error " +
            std::to_string(error) + ").");
    }
}

FileSystemSettingsRepository::FileSystemSettingsRepository(
    std::filesystem::path settingsPath)
    : m_settingsPath(std::move(settingsPath))
{
}

SystemSettings FileSystemSettingsRepository::load()
{
    std::error_code error;
    if (!std::filesystem::exists(m_settingsPath, error))
    {
        if (error)
            throw std::runtime_error("Could not check the system settings file.");
        return {};
    }

    std::ifstream input(m_settingsPath, std::ios::binary);
    if (!input)
        throw std::runtime_error("Could not open the system settings file.");

    std::string companyName;
    std::getline(input, companyName);
    if (input.bad())
        throw std::runtime_error("Could not read the system settings file.");
    if (companyName.empty())
        companyName = kDefaultCompanyName;
    SystemSettings settings;
    settings.companyName = companyName;
    std::getline(input, settings.dateFormat);
    std::getline(input, settings.timeFormat);
    std::getline(input, settings.reportingPeriod);
    std::getline(input, settings.theme);
    std::string pageSize;
    std::getline(input, pageSize);
    if (!pageSize.empty())
    {
        try
        {
            settings.pageSize = std::stoi(pageSize);
        }
        catch (const std::exception&)
        {
            throw std::runtime_error("System settings file is invalid.");
        }
    }
    return settings;
}

void FileSystemSettingsRepository::save(const SystemSettings& settings)
{
    const std::filesystem::path temporaryPath =
        m_settingsPath.wstring() + L".tmp";
    std::error_code error;
    std::filesystem::create_directories(m_settingsPath.parent_path(), error);
    if (error)
        throw std::runtime_error("Could not create the system settings directory.");

    {
        std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
        if (!output)
            throw std::runtime_error("Could not write the system settings file.");
        output << settings.companyName << '\n'
               << settings.dateFormat << '\n'
               << settings.timeFormat << '\n'
               << settings.reportingPeriod << '\n'
               << settings.theme << '\n'
               << settings.pageSize << '\n';
        output.flush();
        if (!output)
            throw std::runtime_error("Could not finish writing system settings.");
    }

    if (!MoveFileExW(temporaryPath.c_str(), m_settingsPath.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        const DWORD lastError = GetLastError();
        DeleteFileW(temporaryPath.c_str());
        throwFileError("Saving system settings", lastError);
    }
}
