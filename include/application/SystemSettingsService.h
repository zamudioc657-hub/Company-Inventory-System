#pragma once

#include "data/ISystemSettingsRepository.h"

class SystemSettingsService
{
public:
    explicit SystemSettingsService(ISystemSettingsRepository& repository);

    SystemSettings getSettings();
    void updateCompanyName(const std::string& companyName);
    void updatePreferences(const SystemSettings& settings);

private:
    ISystemSettingsRepository& m_repository;
};
