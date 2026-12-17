#pragma once

#include <string>
#include <vector>

#include "domain/BackupInfo.h"

class IBackupRepository
{
public:
    virtual ~IBackupRepository() = default;
    virtual std::vector<BackupInfo> listBackups() = 0;
    virtual std::string createBackup() = 0;
    virtual void restoreBackup(const std::string& fileName,
                               const std::string& confirmation) = 0;
};
