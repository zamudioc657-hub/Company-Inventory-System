#pragma once

#include <filesystem>

#include "data/ISystemSettingsRepository.h"

class FileSystemSettingsRepository final : public ISystemSettingsRepository
{
public:
    explicit FileSystemSettingsRepository(std::filesystem::path settingsPath);

    SystemSettings load() override;
    void save(const SystemSettings& settings) override;

private:
    std::filesystem::path m_settingsPath;
};
