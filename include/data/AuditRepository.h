#pragma once

#include "data/IAuditRepository.h"

class DatabaseConnection;

class AuditRepository final : public IAuditRepository
{
public:
    explicit AuditRepository(DatabaseConnection& db);

    void add(const AuditEntry& entry) override;
    std::vector<AuditEntry> listRecent(int limit) override;

private:
    DatabaseConnection& m_db;
};
