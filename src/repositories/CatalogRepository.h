#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"
#include "../models/Models.h"
#include "ListPage.h"

// Categories and suppliers: the two small lookup tables products point at.
class CatalogRepository {
public:
    explicit CatalogRepository(Database& db) : db_(db) {}

    // categories
    std::vector<Category> categories();
    std::optional<Category> categoryById(long long id);
    bool categoryNameTaken(const std::string& name, long long exceptId);
    long long insertCategory(const Category& c, const std::string& createdAt);
    void updateCategory(const Category& c);
    void removeCategory(long long id, long long actorId = 0);  // the deleted record goes to the recycle bin

    // subcategories (categoryId = 0 lists all of them)
    std::vector<Subcategory> subcategories(long long categoryId = 0);
    std::optional<Subcategory> subcategoryById(long long id);
    bool subcategoryNameTaken(long long categoryId, const std::string& name, long long exceptId);
    long long insertSubcategory(const Subcategory& s, const std::string& createdAt);
    void updateSubcategory(const Subcategory& s);
    void removeSubcategory(long long id, long long actorId = 0);
    long long subcategoryProductTotal(long long id);  // every product, archived ones included

    // suppliers
    std::vector<Supplier> suppliers(const std::string& search, const std::string& status,
                                    ListPage* page = nullptr);
    std::optional<Supplier> supplierById(long long id);
    bool supplierNameTaken(const std::string& name, long long exceptId);
    long long insertSupplier(const Supplier& s, const std::string& registeredAt);
    void updateSupplier(const Supplier& s);
    void removeSupplier(long long id, long long actorId = 0);

private:
    Database& db_;
};
