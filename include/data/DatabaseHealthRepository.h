#pragma once

#include "data/IDatabaseHealthRepository.h"

class DatabaseConnection;

class DatabaseHealthRepository final : public IDatabaseHealthRepository
{
public:
    explicit DatabaseHealthRepository(DatabaseConnection& db);
    SystemHealth check() override;

private:
    DatabaseConnection& m_db;
};
