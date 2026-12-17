#pragma once

#include "data/IBackupRepository.h"
#include "data/IDatabaseHealthRepository.h"

class SystemAdministrationService
{
public:
    SystemAdministrationService(IDatabaseHealthRepository& healthRepository,
                                IBackupRepository& backupRepository);
    SystemHealth getDatabaseHealth();
    std::vector<BackupInfo> listBackups();
    std::string createBackup();
    void restoreBackup(const std::string& fileName,
                       const std::string& confirmation);

private:
    IDatabaseHealthRepository& m_healthRepository;
    IBackupRepository& m_backupRepository;
};
