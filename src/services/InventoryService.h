#pragma once

#include <vector>

#include "../core/Json.h"
#include "../repositories/CatalogRepository.h"
#include "../repositories/ProductRepository.h"
#include "AuthService.h"

class InventoryService {
public:
    InventoryService(Database& db, ProductRepository& products, CatalogRepository& catalog)
        : db_(db), products_(products), catalog_(catalog) {}

    std::vector<Product> list(const ProductFilter& filter);
    Product get(long long id);
    Product create(const AuthUser& actor, const Json& body);
    Product update(const AuthUser& actor, long long id, const Json& body);
    void archive(const AuthUser& actor, long long id);
    void restore(const AuthUser& actor, long long id);
    // true = permanently deleted, false = archived because it has sales history
    bool remove(const AuthUser& actor, long long id);

    // body: { mode: "add" | "remove" | "set", quantity, reason }
    Product adjustStock(const AuthUser& actor, long long id, const Json& body);

    std::vector<StockMovement> movements(long long productId);
    std::vector<StockMovement> recentMovements();
    std::vector<StockMovement> supplierDeliveries(long long supplierId);
    void setImage(long long id, const std::string& imagePath);

private:
    Product readProductFields(const Json& body, long long existingId);

    Database& db_;
    ProductRepository& products_;
    CatalogRepository& catalog_;
};
