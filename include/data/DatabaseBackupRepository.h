#pragma once

#include "data/IBackupRepository.h"

struct DatabaseConfig;

class DatabaseBackupRepository final : public IBackupRepository
{
public:
    explicit DatabaseBackupRepository(DatabaseConfig config);
    ~DatabaseBackupRepository();
    DatabaseBackupRepository(const DatabaseBackupRepository&) = delete;
    DatabaseBackupRepository& operator=(const DatabaseBackupRepository&) = delete;

    std::vector<BackupInfo> listBackups() override;
    std::string createBackup() override;
    void restoreBackup(const std::string& fileName,
                       const std::string& confirmation) override;

private:
    struct Impl;
    Impl* m_impl;
};
