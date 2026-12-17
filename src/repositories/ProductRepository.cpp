#include "ProductRepository.h"

#include "RecycleBin.h"

namespace {

const char* kProductSelect =
    "SELECT p.id, p.sku, p.name, p.category_id, c.name AS category_name, c.inventory_type, "
    "p.subcategory_id, sc.name AS subcategory_name, p.supplier_id, s.name AS supplier_name, "
    "p.description, p.image, p.purchase_price, p.selling_price, p.quantity, p.min_stock, p.unit, p.status, "
    "p.created_at, p.updated_at "
    "FROM products p JOIN categories c ON c.id = p.category_id "
    "LEFT JOIN subcategories sc ON sc.id = p.subcategory_id "
    "LEFT JOIN suppliers s ON s.id = p.supplier_id ";

StockMovement movementFrom(const Row& r) {
    StockMovement m;
    m.id = r.i64("id");
    m.productId = r.i64("product_id");
    m.productName = r.str("product_name");
    m.productSku = r.str("sku");
    m.userId = r.i64("user_id");
    m.userName = r.str("user_name");
    m.type = r.str("movement_type");
    m.change = r.i64("quantity_change");
    m.after = r.i64("quantity_after");
    m.reason = r.str("reason");
    m.reference = r.str("reference");
    m.createdAt = r.str("created_at");
    return m;
}

const char* kMovementSelect =
    "SELECT m.id, m.product_id, p.name AS product_name, p.sku, m.user_id, u.full_name AS user_name, "
    "m.movement_type, m.quantity_change, m.quantity_after, m.reason, m.reference, m.created_at "
    "FROM inventory_movements m JOIN products p ON p.id = m.product_id JOIN users u ON u.id = m.user_id ";

}  // namespace

Product ProductRepository::fromRow(const Row& r) {
    Product p;
    p.id = r.i64("id");
    p.sku = r.str("sku");
    p.name = r.str("name");
    p.categoryId = r.i64("category_id");
    p.categoryName = r.str("category_name");
    p.inventoryType = r.str("inventory_type");
    p.subcategoryId = r.isNull("subcategory_id") ? 0 : r.i64("subcategory_id");
    p.subcategoryName = r.str("subcategory_name");
    p.supplierId = r.isNull("supplier_id") ? 0 : r.i64("supplier_id");
    p.supplierName = r.str("supplier_name");
    p.description = r.str("description");
    p.image = r.str("image");
    p.purchaseCents = r.cents("purchase_price");
    p.sellingCents = r.cents("selling_price");
    p.quantity = r.i64("quantity");
    p.minStock = r.i64("min_stock");
    p.unit = r.str("unit");
    p.status = r.str("status");
    p.createdAt = r.str("created_at");
    p.updatedAt = r.str("updated_at");
    return p;
}

std::vector<Product> ProductRepository::list(const ProductFilter& f) {
    std::string sql = std::string(kProductSelect) + "WHERE 1 = 1 ";
    Params params;

    if (f.status == "active" || f.status == "archived") {
        sql += "AND p.status = ? ";
        params.push_back(f.status);
    }
    if (!f.search.empty()) {
        sql += "AND (p.name LIKE ? OR p.sku LIKE ?) ";
        std::string like = "%" + f.search + "%";
        params.push_back(like);
        params.push_back(like);
    }
    if (f.categoryId > 0) {
        sql += "AND p.category_id = ? ";
        params.push_back(f.categoryId);
    }
    if (f.subcategoryId > 0) {
        sql += "AND p.subcategory_id = ? ";
        params.push_back(f.subcategoryId);
    }
    if (!f.inventoryType.empty()) {
        sql += "AND c.inventory_type = ? ";
        params.push_back(f.inventoryType);
    }
    if (f.supplierId > 0) {
        sql += "AND p.supplier_id = ? ";
        params.push_back(f.supplierId);
    }
    if (f.stock == "out_of_stock") sql += "AND p.quantity <= 0 ";
    else if (f.stock == "low_stock") sql += "AND p.quantity > 0 AND p.quantity <= p.min_stock ";
    else if (f.stock == "in_stock") sql += "AND p.quantity > p.min_stock ";

    // only whitelisted columns ever reach the ORDER BY
    std::string column = "p.name";
    if (f.sortBy == "sku") column = "p.sku";
    else if (f.sortBy == "quantity") column = "p.quantity";
    else if (f.sortBy == "price") column = "p.selling_price";
    else if (f.sortBy == "date") column = "p.created_at";
    sql += "ORDER BY " + column + (f.descending ? " DESC" : " ASC") + ", p.id ASC";

    std::vector<Product> out;
    for (const auto& r : db_.query(sql, params)) out.push_back(fromRow(r));
    return out;
}

std::optional<Product> ProductRepository::findById(long long id) {
    auto rows = db_.query(std::string(kProductSelect) + "WHERE p.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return fromRow(rows.front());
}

std::optional<Product> ProductRepository::findBySku(const std::string& sku) {
    auto rows = db_.query(std::string(kProductSelect) + "WHERE LOWER(p.sku) = LOWER(?)", {sku});
    if (rows.empty()) return std::nullopt;
    return fromRow(rows.front());
}

bool ProductRepository::skuTaken(const std::string& sku, long long exceptId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM products WHERE LOWER(sku) = LOWER(?) AND id <> ?",
                         {sku, exceptId}) > 0;
}

long long ProductRepository::insert(const Product& p, const std::string& now) {
    db_.execute(
        "INSERT INTO products (sku, name, category_id, subcategory_id, supplier_id, description, image, purchase_price, "
        "selling_price, quantity, min_stock, unit, status, created_at, updated_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
        {p.sku, p.name, p.categoryId, p.subcategoryId > 0 ? DbValue(p.subcategoryId) : DbValue(),
         p.supplierId > 0 ? DbValue(p.supplierId) : DbValue(), p.description, p.image,
         static_cast<double>(p.purchaseCents) / 100.0, static_cast<double>(p.sellingCents) / 100.0, p.quantity,
         p.minStock, p.unit, p.status, now, now});
    return db_.lastInsertId();
}

void ProductRepository::update(const Product& p, const std::string& now) {
    db_.execute(
        "UPDATE products SET sku = ?, name = ?, category_id = ?, subcategory_id = ?, supplier_id = ?, description = ?, "
        "purchase_price = ?, selling_price = ?, min_stock = ?, unit = ?, updated_at = ? WHERE id = ?",
        {p.sku, p.name, p.categoryId, p.subcategoryId > 0 ? DbValue(p.subcategoryId) : DbValue(),
         p.supplierId > 0 ? DbValue(p.supplierId) : DbValue(), p.description,
         static_cast<double>(p.purchaseCents) / 100.0, static_cast<double>(p.sellingCents) / 100.0, p.minStock, p.unit,
         now, p.id});
}

void ProductRepository::setStatus(long long id, const std::string& status, const std::string& now) {
    db_.execute("UPDATE products SET status = ?, updated_at = ? WHERE id = ?", {status, now, id});
}

void ProductRepository::setImage(long long id, const std::string& image) {
    db_.execute("UPDATE products SET image = ? WHERE id = ?", {image, id});
}

void ProductRepository::remove(long long id, long long actorId) {
    RecycleBin(db_).keep("product", id, actorId);  // the caller's transaction covers the copy and the delete
    db_.execute("DELETE FROM inventory_movements WHERE product_id = ?", {id});
    db_.execute("DELETE FROM products WHERE id = ?", {id});
}

bool ProductRepository::hasSales(long long id) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM sale_items WHERE product_id = ?", {id}) > 0;
}

bool ProductRepository::changeQuantity(long long id, long long delta, const std::string& now) {
    // The WHERE clause keeps stock from ever going below zero, even with two cashiers at once.
    long long changed = db_.execute(
        "UPDATE products SET quantity = quantity + ?, updated_at = ? WHERE id = ? AND quantity + ? >= 0",
        {delta, now, id, delta});
    return changed == 1;
}

void ProductRepository::setQuantity(long long id, long long quantity, const std::string& now) {
    db_.execute("UPDATE products SET quantity = ?, updated_at = ? WHERE id = ?", {quantity, now, id});
}

void ProductRepository::addMovement(long long productId, long long userId, const std::string& type, long long change,
                                    long long after, const std::string& reason, const std::string& reference,
                                    const std::string& when) {
    db_.execute(
        "INSERT INTO inventory_movements (product_id, user_id, movement_type, quantity_change, quantity_after, "
        "reason, reference, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
        {productId, userId, type, change, after, reason, reference, when});
}

std::vector<StockMovement> ProductRepository::movements(long long productId, long long limit) {
    std::vector<StockMovement> out;
    for (const auto& r : db_.query(std::string(kMovementSelect) + "WHERE m.product_id = ? ORDER BY m.id DESC LIMIT " +
                                       std::to_string(limit),
                                   {productId}))
        out.push_back(movementFrom(r));
    return out;
}

std::vector<StockMovement> ProductRepository::supplierMovements(long long supplierId, long long limit) {
    std::vector<StockMovement> out;
    for (const auto& r : db_.query(std::string(kMovementSelect) + "WHERE p.supplier_id = ? AND m.movement_type IN ('restock', 'initial') ORDER BY m.id DESC LIMIT " +
                                       std::to_string(limit),
                                   {supplierId}))
        out.push_back(movementFrom(r));
    return out;
}

std::vector<StockMovement> ProductRepository::recentMovements(long long limit) {
    std::vector<StockMovement> out;
    for (const auto& r : db_.query(std::string(kMovementSelect) + "ORDER BY m.id DESC LIMIT " + std::to_string(limit)))
        out.push_back(movementFrom(r));
    return out;
}
