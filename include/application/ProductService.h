#pragma once

#include <vector>

#include "application/ServiceErrors.h"
#include "data/IProductRepository.h"

// Business rules for products. Validates input, then delegates to the
// repository. (The database also enforces constraints as a last line of
// defence, because checks here cannot prevent races.)
class ProductService
{
public:
    explicit ProductService(IProductRepository& repository);

    std::vector<Product> listProducts(bool includeInactive);
    Product getProduct(int id);

    // Returns the stored product (with its new id).
    Product createProduct(Product product);

    // Updates descriptive fields; stock quantity is not changed here.
    Product updateProduct(Product product);

    void deactivateProduct(int id);
    void activateProduct(int id);

    std::vector<Category> listCategories();

private:
    void validate(Product& product);

    IProductRepository& m_repository;
};
