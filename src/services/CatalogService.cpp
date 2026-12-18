#include "CatalogService.h"

#include "../core/Errors.h"
#include "../core/Util.h"
#include "UploadService.h"
#include "Validation.h"

Category CatalogService::category(long long id) {
    auto c = repo_.categoryById(id);
    if (!c) throw notFound("Category not found.");
    return *c;
}

const std::vector<std::pair<std::string, std::string>>& CatalogService::inventoryTypes() {
    static const std::vector<std::pair<std::string, std::string>> types = {
        {"general", "General merchandise"}, {"ammunition", "Ammunition"}, {"rental", "Rental equipment"}};
    return types;
}

std::string CatalogService::readInventoryType(const Json& body, const std::string& fallback) {
    std::string type = util::trim(body.at("inventory_type").str(fallback));
    for (const auto& t : inventoryTypes())
        if (t.first == type) return type;
    throw badRequest("Choose a valid inventory type.");
}

std::string CatalogService::readImage(const Json& body, const std::string& fallback) {
    if (!body.has("image")) return fallback;
    std::string path = util::trim(body.at("image").str());
    if (!uploads::pathOk(path)) throw badRequest("Invalid image path.");
    return path;
}

Category CatalogService::createCategory(const Json& body) {
    Category c;
    c.name = validate::text(body, "name", "Category name", 80);
    c.description = validate::text(body, "description", "Description", 255, false);
    c.inventoryType = readInventoryType(body, "general");
    c.image = readImage(body, "");
    if (repo_.categoryNameTaken(c.name, 0)) throw conflict("A category named '" + c.name + "' already exists.");
    long long id = repo_.insertCategory(c, util::nowTimestamp());
    return category(id);
}

Category CatalogService::updateCategory(long long id, const Json& body) {
    Category c = category(id);
    c.name = validate::text(body, "name", "Category name", 80);
    c.description = validate::text(body, "description", "Description", 255, false);
    c.inventoryType = readInventoryType(body, c.inventoryType);
    c.image = readImage(body, c.image);  // the form may leave the picture out: keep it
    if (repo_.categoryNameTaken(c.name, id)) throw conflict("A category named '" + c.name + "' already exists.");
    repo_.updateCategory(c);
    return category(id);
}

Subcategory CatalogService::subcategory(long long id) {
    auto s = repo_.subcategoryById(id);
    if (!s) throw notFound("Subcategory not found.");
    return *s;
}

Subcategory CatalogService::createSubcategory(long long categoryId, const Json& body) {
    category(categoryId);
    Subcategory s;
    s.categoryId = categoryId;
    s.name = validate::text(body, "name", "Subcategory name", 80);
    s.description = validate::text(body, "description", "Description", 255, false);
    if (repo_.subcategoryNameTaken(categoryId, s.name, 0))
        throw conflict("This category already has a subcategory named '" + s.name + "'.");
    return subcategory(repo_.insertSubcategory(s, util::nowTimestamp()));
}

// A subcategory stays under its category: moving it would orphan the products that use it.
Subcategory CatalogService::updateSubcategory(long long id, const Json& body) {
    Subcategory s = subcategory(id);
    s.name = validate::text(body, "name", "Subcategory name", 80);
    s.description = validate::text(body, "description", "Description", 255, false);
    if (repo_.subcategoryNameTaken(s.categoryId, s.name, id))
        throw conflict("This category already has a subcategory named '" + s.name + "'.");
    repo_.updateSubcategory(s);
    return subcategory(id);
}

void CatalogService::deleteSubcategory(long long id, long long actorId) {
    subcategory(id);
    if (repo_.subcategoryProductTotal(id) > 0)
        throw conflict("This subcategory is still used by products (including archived ones). Move them first, then delete it.");
    repo_.removeSubcategory(id, actorId);
}

void CatalogService::deleteCategory(long long id, long long actorId) {
    Category existing = category(id);
    if (!existing.subcategories.empty())
        throw conflict("This category still has subcategories. Delete them first.");
    // archived products still point at the category, so count every product, not just active ones
    try {
        repo_.removeCategory(id, actorId);
    } catch (const DbError&) {
        throw conflict("This category still has products (including archived ones). Move them first, then delete it.");
    }
}

std::vector<Supplier> CatalogService::suppliers(const std::string& search, const std::string& status,
                                                ListPage* page) {
    validate::statusFilter(status);
    return repo_.suppliers(util::trim(search), status, page);
}

Supplier CatalogService::supplier(long long id) {
    auto s = repo_.supplierById(id);
    if (!s) throw notFound("Supplier not found.");
    return *s;
}

Supplier CatalogService::readSupplier(const Json& body, long long id) {
    validate::textFields(body, {"name", "contact_person", "phone", "email", "address", "photo", "status"});
    Supplier s;
    s.id = id;
    s.name = validate::text(body, "name", "Supplier name", 120);
    s.contactPerson = validate::text(body, "contact_person", "Contact person", 100, false);
    s.phone = validate::text(body, "phone", "Contact number", 40, false);
    s.email = validate::text(body, "email", "Email address", 120, false);
    if (!s.email.empty() && (s.email.find('@') == std::string::npos || s.email.find(' ') != std::string::npos))
        throw badRequest("Email address does not look right.");
    s.address = validate::text(body, "address", "Business address", 255, false);
    s.photo = util::trim(body.at("photo").str(""));
    if (!uploads::pathOk(s.photo)) throw badRequest("Invalid image path.");
    s.status = body.at("status").str("active");
    if (s.status != "active" && s.status != "inactive") throw badRequest("Invalid supplier status.");
    if (repo_.supplierNameTaken(s.name, id)) throw conflict("A supplier named '" + s.name + "' already exists.");
    return s;
}

Supplier CatalogService::createSupplier(const Json& body) {
    Supplier s = readSupplier(body, 0);
    long long id = repo_.insertSupplier(s, util::nowTimestamp());
    return supplier(id);
}

Supplier CatalogService::updateSupplier(long long id, const Json& body) {
    Supplier current = supplier(id);
    Supplier s = readSupplier(body, id);
    if (!body.has("status")) s.status = current.status;
    if (!body.has("photo")) s.photo = current.photo;  // the form may leave the picture out: keep it
    repo_.updateSupplier(s);
    return supplier(id);
}

void CatalogService::deleteSupplier(long long id, long long actorId) {
    Supplier s = supplier(id);
    if (s.productCount > 0)
        throw conflict("This supplier still has products. Mark it as inactive instead, or reassign the products.");
    repo_.removeSupplier(id, actorId);
}
