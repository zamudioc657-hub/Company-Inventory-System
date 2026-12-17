#pragma once

#include "data/IProductRepository.h"

class DatabaseConnection;

// MariaDB implementation. All queries are prepared statements; user input is
// only ever bound as parameters, never concatenated into SQL.
class ProductRepository : public IProductRepository
{
public:
    // The connection is shared and must outlive the repository.
    explicit ProductRepository(DatabaseConnection& db);

    int create(const Product& product) override;
    std::vector<Product> getAll(bool includeInactive) override;
    std::optional<Product> getById(int id) override;
    void update(const Product& product) override;
    void deactivate(int id) override;
    void activate(int id) override;
    bool skuExists(const std::string& sku, int excludeId) override;
    bool categoryExists(int categoryId) override;
    bool activeSupplierExists(int supplierId) override;
    std::vector<Category> getCategories() override;

private:
    DatabaseConnection& m_db;
};
