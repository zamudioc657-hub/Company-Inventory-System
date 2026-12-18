#include "CatalogRepository.h"

#include "RecycleBin.h"

namespace {

Category categoryFrom(const Row& r) {
    Category c;
    c.id = r.i64("id");
    c.name = r.str("name");
    c.description = r.str("description");
    c.inventoryType = r.str("inventory_type");
    c.image = r.str("image");
    c.createdAt = r.str("created_at");
    c.productCount = r.i64("product_count");
    return c;
}

Subcategory subcategoryFrom(const Row& r) {
    Subcategory s;
    s.id = r.i64("id");
    s.categoryId = r.i64("category_id");
    s.name = r.str("name");
    s.description = r.str("description");
    s.createdAt = r.str("created_at");
    s.productCount = r.i64("product_count");
    return s;
}

Supplier supplierFrom(const Row& r) {
    Supplier s;
    s.id = r.i64("id");
    s.name = r.str("name");
    s.contactPerson = r.str("contact_person");
    s.phone = r.str("phone");
    s.email = r.str("email");
    s.address = r.str("address");
    s.status = r.str("status");
    s.registeredAt = r.str("registered_at");
    s.photo = r.str("photo");
    s.productCount = r.i64("product_count");
    return s;
}

const char* kCategorySelect =
    "SELECT c.id, c.name, c.description, c.inventory_type, c.image, c.created_at, "
    "(SELECT COUNT(*) FROM products p WHERE p.category_id = c.id AND p.status = 'active') AS product_count "
    "FROM categories c ";

const char* kSubcategorySelect =
    "SELECT s.id, s.category_id, s.name, s.description, s.created_at, "
    "(SELECT COUNT(*) FROM products p WHERE p.subcategory_id = s.id AND p.status = 'active') AS product_count "
    "FROM subcategories s ";

const char* kSupplierSelect =
    "SELECT s.id, s.name, s.contact_person, s.phone, s.email, s.address, s.status, s.registered_at, s.photo, "
    "(SELECT COUNT(*) FROM products p WHERE p.supplier_id = s.id AND p.status = 'active') AS product_count "
    "FROM suppliers s ";

}  // namespace

std::vector<Category> CatalogRepository::categories() {
    std::vector<Category> out;
    for (const auto& r : db_.query(std::string(kCategorySelect) + "ORDER BY c.name")) out.push_back(categoryFrom(r));
    for (const auto& s : subcategories()) {
        for (auto& c : out)
            if (c.id == s.categoryId) c.subcategories.push_back(s);
    }
    return out;
}

std::optional<Category> CatalogRepository::categoryById(long long id) {
    auto rows = db_.query(std::string(kCategorySelect) + "WHERE c.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    Category c = categoryFrom(rows.front());
    c.subcategories = subcategories(id);
    return c;
}

std::vector<Subcategory> CatalogRepository::subcategories(long long categoryId) {
    std::vector<Subcategory> out;
    std::string sql = std::string(kSubcategorySelect);
    Params p;
    if (categoryId > 0) {
        sql += "WHERE s.category_id = ? ";
        p.push_back(categoryId);
    }
    sql += "ORDER BY s.name";
    for (const auto& r : db_.query(sql, p)) out.push_back(subcategoryFrom(r));
    return out;
}

std::optional<Subcategory> CatalogRepository::subcategoryById(long long id) {
    auto rows = db_.query(std::string(kSubcategorySelect) + "WHERE s.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return subcategoryFrom(rows.front());
}

bool CatalogRepository::subcategoryNameTaken(long long categoryId, const std::string& name, long long exceptId) {
    return db_.scalarInt(
               "SELECT COUNT(*) AS v FROM subcategories WHERE category_id = ? AND LOWER(name) = LOWER(?) AND id <> ?",
               {categoryId, name, exceptId}) > 0;
}

long long CatalogRepository::insertSubcategory(const Subcategory& s, const std::string& createdAt) {
    db_.execute("INSERT INTO subcategories (category_id, name, description, created_at) VALUES (?, ?, ?, ?)",
                {s.categoryId, s.name, s.description, createdAt});
    return db_.lastInsertId();
}

void CatalogRepository::updateSubcategory(const Subcategory& s) {
    db_.execute("UPDATE subcategories SET name = ?, description = ? WHERE id = ?", {s.name, s.description, s.id});
}

void CatalogRepository::removeSubcategory(long long id, long long actorId) {
    DbTransaction tx(db_);
    RecycleBin(db_).keep("subcategory", id, actorId);
    db_.execute("DELETE FROM subcategories WHERE id = ?", {id});
    tx.commit();
}

long long CatalogRepository::subcategoryProductTotal(long long id) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM products WHERE subcategory_id = ?", {id});
}

bool CatalogRepository::categoryNameTaken(const std::string& name, long long exceptId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM categories WHERE LOWER(name) = LOWER(?) AND id <> ?",
                         {name, exceptId}) > 0;
}

long long CatalogRepository::insertCategory(const Category& c, const std::string& createdAt) {
    db_.execute("INSERT INTO categories (name, description, inventory_type, image, created_at) VALUES (?, ?, ?, ?, ?)",
                {c.name, c.description, c.inventoryType, c.image, createdAt});
    return db_.lastInsertId();
}

void CatalogRepository::updateCategory(const Category& c) {
    db_.execute("UPDATE categories SET name = ?, description = ?, inventory_type = ?, image = ? WHERE id = ?",
                {c.name, c.description, c.inventoryType, c.image, c.id});
}

void CatalogRepository::removeCategory(long long id, long long actorId) {
    DbTransaction tx(db_);
    RecycleBin(db_).keep("category", id, actorId);
    db_.execute("DELETE FROM categories WHERE id = ?", {id});
    tx.commit();
}

std::vector<Supplier> CatalogRepository::suppliers(const std::string& search, const std::string& status,
                                                   ListPage* page) {
    std::string sql = "WHERE 1 = 1 ";
    Params p;
    if (!search.empty()) {
        sql += "AND (s.name LIKE ? OR s.contact_person LIKE ? OR s.email LIKE ?) ";
        std::string like = "%" + search + "%";
        p.push_back(like);
        p.push_back(like);
        p.push_back(like);
    }
    if (!status.empty()) {
        sql += "AND s.status = ? ";
        p.push_back(status);
    }
    if (page && page->size)
        page->setTotal(db_.scalarInt("SELECT COUNT(*) AS v FROM suppliers s " + sql, p));
    sql = kSupplierSelect + sql + "ORDER BY s.name, s.id";
    if (page) sql += page->limit();
    std::vector<Supplier> out;
    for (const auto& r : db_.query(sql, p)) out.push_back(supplierFrom(r));
    return out;
}

std::optional<Supplier> CatalogRepository::supplierById(long long id) {
    auto rows = db_.query(std::string(kSupplierSelect) + "WHERE s.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return supplierFrom(rows.front());
}

bool CatalogRepository::supplierNameTaken(const std::string& name, long long exceptId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM suppliers WHERE LOWER(name) = LOWER(?) AND id <> ?",
                         {name, exceptId}) > 0;
}

long long CatalogRepository::insertSupplier(const Supplier& s, const std::string& registeredAt) {
    db_.execute(
        "INSERT INTO suppliers (name, contact_person, phone, email, address, status, registered_at, photo) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
        {s.name, s.contactPerson, s.phone, s.email, s.address, s.status, registeredAt, s.photo});
    return db_.lastInsertId();
}

void CatalogRepository::updateSupplier(const Supplier& s) {
    db_.execute(
        "UPDATE suppliers SET name = ?, contact_person = ?, phone = ?, email = ?, address = ?, status = ?, photo = ? WHERE id = ?",
        {s.name, s.contactPerson, s.phone, s.email, s.address, s.status, s.photo, s.id});
}

void CatalogRepository::removeSupplier(long long id, long long actorId) {
    DbTransaction tx(db_);
    RecycleBin(db_).keep("supplier", id, actorId);
    db_.execute("DELETE FROM suppliers WHERE id = ?", {id});
    tx.commit();
}
