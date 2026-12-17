#pragma once

#include <optional>
#include <string>
#include <vector>

#include "domain/Category.h"
#include "domain/Product.h"
#include "data/RepositoryErrors.h"

// Storage interface for products. ProductService depends on this interface
// (not on MariaDB), which keeps the business rules unit-testable.
class IProductRepository
{
public:
    virtual ~IProductRepository() = default;

    // Inserts a product and returns its new id.
    virtual int create(const Product& product) = 0;

    virtual std::vector<Product> getAll(bool includeInactive) = 0;
    virtual std::optional<Product> getById(int id) = 0;

    // Updates descriptive fields. Does NOT change quantity.
    virtual void update(const Product& product) = 0;

    // Soft delete: products are kept for stock history.
    virtual void deactivate(int id) = 0;
    virtual void activate(int id) = 0;

    // True if another product (id != excludeId) already uses this SKU.
    virtual bool skuExists(const std::string& sku, int excludeId) = 0;

    virtual bool categoryExists(int categoryId) = 0;
    virtual bool activeSupplierExists(int supplierId) = 0;
    virtual std::vector<Category> getCategories() = 0;
};
