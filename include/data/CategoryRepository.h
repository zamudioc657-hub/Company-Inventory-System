#pragma once

#include "data/ICategoryRepository.h"

class DatabaseConnection;

class CategoryRepository : public ICategoryRepository
{
public:
    explicit CategoryRepository(DatabaseConnection& db);

    int create(const Category& category) override;
    std::vector<Category> getAll(bool includeInactive) override;
    std::optional<Category> getById(int id) override;
    void update(const Category& category) override;
    void deactivate(int id) override;
    bool nameExists(const std::string& name, int excludeId) override;

private:
    DatabaseConnection& m_db;
};
