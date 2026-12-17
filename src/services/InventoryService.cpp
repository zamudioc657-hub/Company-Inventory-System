#include "InventoryService.h"

#include "../core/Errors.h"
#include "../core/Util.h"
#include "../repositories/NotificationRepository.h"
#include "UploadService.h"
#include "Validation.h"

namespace {

const long long kMaxStock = 1000000;

}  // namespace

std::vector<Product> InventoryService::list(const ProductFilter& filter) { return products_.list(filter); }

Product InventoryService::get(long long id) {
    auto p = products_.findById(id);
    if (!p) throw notFound("Product not found.");
    return *p;
}

// Shared by create and update. Quantity is deliberately not handled here, stock only
// changes through the initial quantity on create or through adjustStock().
Product InventoryService::readProductFields(const Json& body, long long existingId) {
    Product p;
    p.id = existingId;
    p.name = validate::text(body, "name", "Product name", 150);
    p.sku = validate::text(body, "sku", "Product code / SKU", 40);
    for (auto& c : p.sku) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (p.sku.size() < 2 || !validate::simpleToken(p.sku))
        throw badRequest("Product code may only contain letters, numbers, dot, dash and underscore.");
    if (products_.skuTaken(p.sku, existingId)) throw conflict("Another product already uses the code " + p.sku + ".");

    p.categoryId = validate::whole(body, "category_id", "Category", 1, 2000000000LL);
    if (!catalog_.categoryById(p.categoryId)) throw badRequest("Please choose a valid category.");

    // optional; it must belong to the chosen category
    p.subcategoryId = validate::whole(body, "subcategory_id", "Subcategory", 0, 2000000000LL, false, 0);
    if (p.subcategoryId > 0) {
        auto sub = catalog_.subcategoryById(p.subcategoryId);
        if (!sub || sub->categoryId != p.categoryId)
            throw badRequest("Please choose a subcategory that belongs to the selected category.");
    }

    p.supplierId = validate::whole(body, "supplier_id", "Supplier", 0, 2000000000LL, false, 0);
    if (p.supplierId > 0 && !catalog_.supplierById(p.supplierId)) throw badRequest("Please choose a valid supplier.");

    p.description = validate::text(body, "description", "Description", 1000, false);
    p.purchaseCents = validate::money(body, "purchase_price", "Purchase price");
    p.sellingCents = validate::money(body, "selling_price", "Selling price");
    p.minStock = validate::whole(body, "min_stock", "Minimum stock level", 0, kMaxStock);
    p.unit = validate::text(body, "unit", "Unit of measurement", 20);

    p.image = util::trim(body.at("image").str());
    if (!uploads::pathOk(p.image)) throw badRequest("Invalid image path.");
    return p;
}

Product InventoryService::create(const AuthUser& actor, const Json& body) {
    Product p = readProductFields(body, 0);
    p.quantity = validate::whole(body, "quantity", "Initial quantity", 0, kMaxStock, false, 0);
    p.status = "active";
    std::string now = util::nowTimestamp();

    DbTransaction tx(db_);
    p.id = products_.insert(p, now);
    products_.addMovement(p.id, actor.id, "initial", p.quantity, p.quantity, "Product created", "", now);
    tx.commit();
    return get(p.id);
}

Product InventoryService::update(const AuthUser&, long long id, const Json& body) {
    auto existing = products_.findById(id);
    if (!existing) throw notFound("Product not found.");

    Product p = readProductFields(body, id);
    if (!body.has("image")) p.image = existing->image;  // keep the photo when the form does not send one
    products_.update(p, util::nowTimestamp());
    if (body.has("image")) products_.setImage(id, p.image);
    return get(id);
}

void InventoryService::archive(const AuthUser&, long long id) {
    get(id);
    products_.setStatus(id, "archived", util::nowTimestamp());
}

void InventoryService::restore(const AuthUser&, long long id) {
    get(id);
    products_.setStatus(id, "active", util::nowTimestamp());
}

bool InventoryService::remove(const AuthUser& actor, long long id) {
    get(id);
    if (products_.hasSales(id)) {
        products_.setStatus(id, "archived", util::nowTimestamp());
        return false;
    }
    DbTransaction tx(db_);
    products_.remove(id, actor.id);
    tx.commit();
    return true;
}

Product InventoryService::adjustStock(const AuthUser& actor, long long id, const Json& body) {
    Product p = get(id);
    if (p.status != "active") throw badRequest("Restore the product before adjusting its stock.");

    std::string mode = body.at("mode").str();
    long long qty = validate::whole(body, "quantity", "Quantity", 0, kMaxStock);
    std::string reason = validate::text(body, "reason", "Reason", 255);
    if (reason.size() < 3) throw badRequest("Please give a short reason for the adjustment.");

    long long delta = 0;
    std::string type = "adjustment";
    if (mode == "add") {
        if (qty == 0) throw badRequest("Quantity must be at least 1.");
        delta = qty;
        type = "restock";
    } else if (mode == "remove") {
        if (qty == 0) throw badRequest("Quantity must be at least 1.");
        delta = -qty;
    } else if (mode == "set") {
        delta = qty - p.quantity;
        if (delta == 0) throw badRequest("The stock is already " + std::to_string(qty) + ".");
    } else {
        throw badRequest("Choose how to adjust the stock.");
    }
    if (p.quantity + delta < 0) throw badRequest("Stock cannot go below zero (currently " + std::to_string(p.quantity) + ").");
    if (p.quantity + delta > kMaxStock) throw badRequest("Quantity is too large.");

    std::string now = util::nowTimestamp();
    DbTransaction tx(db_);
    if (!products_.changeQuantity(id, delta, now)) throw conflict("Stock changed while you were editing. Please reload and try again.");
    products_.addMovement(id, actor.id, type, delta, p.quantity + delta, reason, "", now);
    if (delta < 0) NotificationRepository(db_).stockChanged(id, p.name, p.quantity, p.quantity + delta, p.minStock);
    tx.commit();
    return get(id);
}

std::vector<StockMovement> InventoryService::movements(long long productId) {
    get(productId);
    return products_.movements(productId, 200);
}

std::vector<StockMovement> InventoryService::supplierDeliveries(long long supplierId) { return products_.supplierMovements(supplierId, 300); }

std::vector<StockMovement> InventoryService::recentMovements() { return products_.recentMovements(300); }

void InventoryService::setImage(long long id, const std::string& imagePath) {
    get(id);
    if (!uploads::pathOk(imagePath)) throw badRequest("Invalid image path.");
    products_.setImage(id, imagePath);
}
