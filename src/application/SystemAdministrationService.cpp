#include "application/SystemAdministrationService.h"

SystemAdministrationService::SystemAdministrationService(
    IDatabaseHealthRepository& healthRepository,
    IBackupRepository& backupRepository)
    : m_healthRepository(healthRepository),
      m_backupRepository(backupRepository)
{
}

SystemHealth SystemAdministrationService::getDatabaseHealth()
{
    return m_healthRepository.check();
}

std::vector<BackupInfo> SystemAdministrationService::listBackups()
{
    return m_backupRepository.listBackups();
}

std::string SystemAdministrationService::createBackup()
{
    return m_backupRepository.createBackup();
}

void SystemAdministrationService::restoreBackup(
    const std::string& fileName, const std::string& confirmation)
{
    m_backupRepository.restoreBackup(fileName, confirmation);
}
