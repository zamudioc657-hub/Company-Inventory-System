#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"
#include "../models/Models.h"

struct ProductFilter {
    std::string search;
    long long categoryId = 0;
    long long subcategoryId = 0;
    std::string inventoryType;      // general / ammunition / rental, or empty for all
    long long supplierId = 0;
    std::string status = "active";  // active / archived / all
    std::string stock;              // in_stock / low_stock / out_of_stock / empty
    std::string sortBy = "name";    // name, sku, quantity, price, date
    bool descending = false;
};

class ProductRepository {
public:
    explicit ProductRepository(Database& db) : db_(db) {}

    std::vector<Product> list(const ProductFilter& f);
    std::optional<Product> findById(long long id);
    std::optional<Product> findBySku(const std::string& sku);
    bool skuTaken(const std::string& sku, long long exceptId);

    long long insert(const Product& p, const std::string& now);
    void update(const Product& p, const std::string& now);
    void setStatus(long long id, const std::string& status, const std::string& now);
    void setImage(long long id, const std::string& image);
    void remove(long long id, long long actorId = 0);  // also clears the movement history of the product
    bool hasSales(long long id);

    // Stock handling. adjust returns false if the guarded update touched nothing.
    bool changeQuantity(long long id, long long delta, const std::string& now);
    void setQuantity(long long id, long long quantity, const std::string& now);
    void addMovement(long long productId, long long userId, const std::string& type, long long change,
                     long long after, const std::string& reason, const std::string& reference,
                     const std::string& when);
    std::vector<StockMovement> movements(long long productId, long long limit);
    std::vector<StockMovement> recentMovements(long long limit);
    // stock that came in from one supplier (delivered stock and opening stock of its products), newest first
    std::vector<StockMovement> supplierMovements(long long supplierId, long long limit);

private:
    static Product fromRow(const Row& r);
    Database& db_;
};
