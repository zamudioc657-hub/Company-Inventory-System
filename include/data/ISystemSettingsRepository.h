#pragma once

#include "domain/SystemSettings.h"

class ISystemSettingsRepository
{
public:
    virtual ~ISystemSettingsRepository() = default;
    virtual SystemSettings load() = 0;
    virtual void save(const SystemSettings& settings) = 0;
};
