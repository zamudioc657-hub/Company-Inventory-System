#include "application/SystemSettingsService.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    std::string trim(const std::string& value)
    {
        const auto first = std::find_if_not(
            value.begin(), value.end(), [](unsigned char ch)
            { return std::isspace(ch) != 0; });
        const auto last = std::find_if_not(
            value.rbegin(), value.rend(), [](unsigned char ch)
            { return std::isspace(ch) != 0; }).base();
        if (first >= last)
            return {};
        return std::string(first, last);
    }
}

SystemSettingsService::SystemSettingsService(
    ISystemSettingsRepository& repository)
    : m_repository(repository)
{
}

SystemSettings SystemSettingsService::getSettings()
{
    return m_repository.load();
}

void SystemSettingsService::updateCompanyName(const std::string& companyName)
{
    const std::string normalized = trim(companyName);
    if (normalized.empty())
        throw ValidationError("Company name is required.");
    const size_t characterCount = static_cast<size_t>(std::count_if(
        normalized.begin(), normalized.end(), [](unsigned char ch)
        { return (ch & 0xC0) != 0x80; }));
    if (characterCount > 100)
        throw ValidationError("Company name cannot exceed 100 characters.");
    if (normalized.find_first_of("\r\n") != std::string::npos)
        throw ValidationError("Company name must fit on one line.");

    SystemSettings updated = m_repository.load();
    updated.companyName = normalized;
    m_repository.save(updated);
}

void SystemSettingsService::updatePreferences(const SystemSettings& settings)
{
    if (settings.dateFormat != "yyyy-MM-dd" &&
        settings.dateFormat != "MM/dd/yyyy" &&
        settings.dateFormat != "dd/MM/yyyy")
        throw ValidationError("Unsupported date format.");
    if (settings.timeFormat != "12h" && settings.timeFormat != "24h")
        throw ValidationError("Unsupported time format.");
    if (settings.reportingPeriod != "7" &&
        settings.reportingPeriod != "30" &&
        settings.reportingPeriod != "90")
        throw ValidationError("Unsupported reporting period.");
    if (settings.theme != "system" && settings.theme != "light" &&
        settings.theme != "dark")
        throw ValidationError("Unsupported application theme.");
    if (settings.pageSize != 10 && settings.pageSize != 25 &&
        settings.pageSize != 50 && settings.pageSize != 100)
        throw ValidationError("Unsupported table page size.");

    SystemSettings updated = m_repository.load();
    updated.dateFormat = settings.dateFormat;
    updated.timeFormat = settings.timeFormat;
    updated.reportingPeriod = settings.reportingPeriod;
    updated.theme = settings.theme;
    updated.pageSize = settings.pageSize;
    m_repository.save(updated);
}
