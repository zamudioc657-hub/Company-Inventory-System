#pragma once

#include <string>
#include <utility>
#include <vector>

#include "../core/Json.h"
#include "../repositories/CatalogRepository.h"

class CatalogService {
public:
    explicit CatalogService(CatalogRepository& repo) : repo_(repo) {}

    std::vector<Category> categories() { return repo_.categories(); }
    Category category(long long id);
    Category createCategory(const Json& body);
    Category updateCategory(long long id, const Json& body);
    void deleteCategory(long long id, long long actorId = 0);

    // the inventory types a category can have: code + label
    static const std::vector<std::pair<std::string, std::string>>& inventoryTypes();

    Subcategory subcategory(long long id);
    Subcategory createSubcategory(long long categoryId, const Json& body);
    Subcategory updateSubcategory(long long id, const Json& body);
    void deleteSubcategory(long long id, long long actorId = 0);

    std::vector<Supplier> suppliers(const std::string& search, const std::string& status,
                                    ListPage* page = nullptr);
    Supplier supplier(long long id);
    Supplier createSupplier(const Json& body);
    Supplier updateSupplier(long long id, const Json& body);
    void deleteSupplier(long long id, long long actorId = 0);

private:
    std::string readInventoryType(const Json& body, const std::string& fallback);
    std::string readImage(const Json& body, const std::string& fallback);
    Supplier readSupplier(const Json& body, long long id);

    CatalogRepository& repo_;
};
