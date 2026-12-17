#pragma once

#include "data/ISupplierRepository.h"

class DatabaseConnection;

class SupplierRepository : public ISupplierRepository
{
public:
    explicit SupplierRepository(DatabaseConnection& db);

    int create(const Supplier& supplier) override;
    std::vector<Supplier> getAll(bool includeInactive) override;
    std::optional<Supplier> getById(int id) override;
    void update(const Supplier& supplier) override;
    void deactivate(int id) override;
    bool nameExists(const std::string& name, int excludeId) override;

private:
    DatabaseConnection& m_db;
};
