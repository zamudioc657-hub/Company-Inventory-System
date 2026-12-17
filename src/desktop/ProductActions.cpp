#include "desktop/ProductActions.h"

#include <cmath>
#include <optional>
#include <string>

namespace
{
    std::string optionalIntJson(const std::optional<int>& v)
    {
        return v ? std::to_string(*v) : "null";
    }

    std::string toJson(
        const Product& p,
        const std::optional<int>& previousReorderLevel = std::nullopt)
    {
        std::string out =
            "{\"id\":" + std::to_string(p.id) +
            ",\"sku\":" + json::quote(p.sku) +
            ",\"name\":" + json::quote(p.name) +
            ",\"description\":" + json::quote(p.description) +
            ",\"categoryId\":" + optionalIntJson(p.categoryId) +
            ",\"categoryName\":" + json::quote(p.categoryName) +
            ",\"supplierId\":" + optionalIntJson(p.supplierId) +
            ",\"supplierName\":" + json::quote(p.supplierName) +
            ",\"supplierActive\":" +
            (p.supplierActive ? "true" : "false") +
            // Price travels as a string ("12.50") so JavaScript never
            // turns it into a floating-point number.
            ",\"unitPrice\":" + json::quote(p.unitPrice.toString()) +
            ",\"quantity\":" + std::to_string(p.quantity) +
            ",\"reorderLevel\":" + std::to_string(p.reorderLevel) +
            ",\"active\":" + (p.active ? "true" : "false") +
            ",\"createdAt\":" + json::quote(p.createdAt) +
            ",\"updatedAt\":" + json::quote(p.updatedAt) +
            ",\"revision\":" + json::quote(editRevision(p));
        if (p.ammunition)
        {
            const AmmunitionDetails& details = *p.ammunition;
            out += ",\"ammunition\":{\"manufacturer\":" +
                   json::quote(details.manufacturer) +
                   ",\"caliber\":" + json::quote(details.caliber) +
                   ",\"productType\":" + json::quote(details.productType) +
                   ",\"packagingUnit\":" + json::quote(details.packagingUnit) +
                   ",\"unitsPerPackage\":" +
                   std::to_string(details.unitsPerPackage) +
                   ",\"supplierReference\":" +
                   json::quote(details.supplierReference) +
                   ",\"documentationReference\":" +
                   json::quote(details.documentationReference) +
                   ",\"storageLocation\":" +
                   json::quote(details.storageLocation) +
                   ",\"regulatoryClassification\":" +
                   json::quote(details.regulatoryClassification) + "}";
        }
        else
        {
            out += ",\"ammunition\":null";
        }
        if (previousReorderLevel)
            out += ",\"previousReorderLevel\":" +
                   std::to_string(*previousReorderLevel);
        return out + "}";
    }

    // Absent or null -> nullopt. Present but not a whole number -> error.
    std::optional<int> optionalInt(const json::Value& data, const char* key,
                                   const char* label)
    {
        const json::Value* v = data.find(key);
        if (!v || v->type == json::Value::Type::Null)
            return std::nullopt;

        if (v->type != json::Value::Type::Number ||
            !std::isfinite(v->number) || v->number != std::floor(v->number) ||
            v->number < -2147483648.0 || v->number > 2147483647.0)
            throw ValidationError(std::string(label) +
                                  " must be a whole number.");
        return static_cast<int>(v->number);
    }

    int requiredInt(const json::Value& data, const char* key, const char* label)
    {
        auto v = optionalInt(data, key, label);
        if (!v)
            throw ValidationError(std::string(label) + " is required.");
        return *v;
    }

    std::string optionalString(const json::Value& data, const char* key,
                               const char* label)
    {
        const json::Value* v = data.find(key);
        if (!v || v->type == json::Value::Type::Null)
            return {};
        if (!v->isString())
            throw ValidationError(std::string(label) + " must be text.");
        return v->string;
    }

    Product parseProduct(const json::Value& data)
    {
        Product p;
        p.sku = optionalString(data, "sku", "SKU");
        p.name = optionalString(data, "name", "Name");
        p.description = optionalString(data, "description", "Description");
        p.categoryId = optionalInt(data, "categoryId", "Category");
        p.supplierId = optionalInt(data, "supplierId", "Supplier");
        p.quantity = optionalInt(data, "quantity", "Quantity").value_or(0);
        p.reorderLevel =
            optionalInt(data, "reorderLevel", "Reorder level").value_or(0);

        if (const json::Value* ammunition = data.find("ammunition");
            ammunition && ammunition->type != json::Value::Type::Null)
        {
            if (!ammunition->isObject())
                throw ValidationError("Ammunition details must be an object.");
            AmmunitionDetails details;
            details.manufacturer =
                optionalString(*ammunition, "manufacturer", "Manufacturer");
            details.caliber =
                optionalString(*ammunition, "caliber", "Caliber");
            details.productType =
                optionalString(*ammunition, "productType", "Product type");
            details.packagingUnit =
                optionalString(*ammunition, "packagingUnit", "Packaging unit");
            details.unitsPerPackage =
                requiredInt(*ammunition, "unitsPerPackage", "Units per package");
            details.supplierReference =
                optionalString(*ammunition, "supplierReference",
                               "Supplier reference");
            details.documentationReference =
                optionalString(*ammunition, "documentationReference",
                               "Documentation reference");
            details.storageLocation =
                optionalString(*ammunition, "storageLocation",
                               "Storage location");
            details.regulatoryClassification =
                optionalString(*ammunition, "regulatoryClassification",
                               "Regulatory classification");
            p.ammunition = std::move(details);
        }

        const json::Value* price = data.find("unitPrice");
        if (!price || price->type == json::Value::Type::Null)
            throw ValidationError("Unit price is required.");
        if (!price->isString())
            throw ValidationError("Unit price must be sent as text.");
        auto money = Money::parse(price->string);
        if (!money)
            throw ValidationError(
                "Unit price must be a number with at most two decimals.");
        p.unitPrice = *money;
        return p;
    }
}

void registerProductActions(MessageHandler& handler,
                            ProductServiceProvider provider)
{
    handler.registerAction(
        "get_products",
        [provider](const json::Value& data) -> std::string
        {
            bool includeInactive = false;
            if (const json::Value* v = data.find("includeInactive"))
            {
                if (v->type != json::Value::Type::Bool)
                    throw ValidationError("'includeInactive' must be true or false.");
                includeInactive = v->boolean;
            }

            std::string out = "{\"products\":[";
            bool first = true;
            for (const Product& p : provider().listProducts(includeInactive))
            {
                if (!first) out += ',';
                first = false;
                out += toJson(p);
            }
            return out + "]}";
        });

    handler.registerAction(
        "get_product",
        [provider](const json::Value& data) -> std::string
        {
            int id = requiredInt(data, "id", "Product id");
            return toJson(provider().getProduct(id));
        });

    handler.registerAction(
        "create_product",
        [provider](const json::Value& data) -> std::string
        {
            Product p = parseProduct(data);
            return toJson(provider().createProduct(std::move(p)));
        });

    handler.registerAction(
        "update_product",
        [provider](const json::Value& data) -> std::string
        {
            Product p = parseProduct(data);
            p.id = requiredInt(data, "id", "Product id");
            p.expectedRevision = optionalString(data, "revision", "Revision");
            if (p.expectedRevision.empty())
                throw ValidationError(
                    "The product revision is required. Reopen the product "
                    "and try again.");
            const Product existing = provider().getProduct(p.id);
            const Product updated = provider().updateProduct(std::move(p));
            return toJson(updated, existing.reorderLevel);
        });

    handler.registerAction(
        "deactivate_product",
        [provider](const json::Value& data) -> std::string
        {
            int id = requiredInt(data, "id", "Product id");
            provider().deactivateProduct(id);
            return "{\"id\":" + std::to_string(id) + "}";
        });

    handler.registerAction(
        "activate_product",
        [provider](const json::Value& data) -> std::string
        {
            const int id = requiredInt(data, "id", "Product id");
            provider().activateProduct(id);
            return "{\"id\":" + std::to_string(id) + "}";
        });

    handler.registerAction(
        "get_categories",
        [provider](const json::Value&) -> std::string
        {
            std::string out = "{\"categories\":[";
            bool first = true;
            for (const Category& c : provider().listCategories())
            {
                if (!first) out += ',';
                first = false;
                out += "{\"id\":" + std::to_string(c.id) +
                       ",\"name\":" + json::quote(c.name) + "}";
            }
            return out + "]}";
        });
}
