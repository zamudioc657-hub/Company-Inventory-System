#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "domain/Money.h"

inline constexpr const char* kProductChanged =
    "Someone else changed this product while you were editing it. Nothing "
    "was saved; close the form and open it again.";

struct AmmunitionDetails
{
    std::string manufacturer;
    std::string caliber;
    std::string productType;
    std::string packagingUnit;
    int unitsPerPackage{1};
    std::string supplierReference;
    std::string documentationReference;
    std::string storageLocation;
    std::string regulatoryClassification;
};

struct Product
{
    int id{};

    std::string sku;
    std::string name;
    std::string description;

    std::optional<int> categoryId;
    std::string categoryName; // read-only, filled in when loading from the DB
    std::optional<int> supplierId;
    std::string supplierName; // read-only, filled in when loading from the DB
    bool supplierActive{true};

    Money unitPrice;      // exact, integer cents (never double)
    int quantity{};       // current stock; changed by stock movements, not by update
    int reorderLevel{};
    std::optional<AmmunitionDetails> ammunition;

    bool active{true};
    std::string createdAt;
    std::string updatedAt;

    // Used by update only: the editRevision() of the record the editor
    // started from. When set, a record changed since then is not overwritten.
    std::string expectedRevision;
};

// Fingerprint of the fields an edit can overwrite. Stock quantity and active
// state are left out, so stock movements do not block a details edit.
inline std::string editRevision(const Product& p)
{
    std::uint64_t hash = 14695981039346656037ull; // FNV-1a
    const auto add = [&hash](const std::string& value)
    {
        // The length prefix keeps adjacent fields from running together.
        for (const char c : std::to_string(value.size()) + ':' + value)
        {
            hash ^= static_cast<unsigned char>(c);
            hash *= 1099511628211ull;
        }
    };
    add(p.sku);
    add(p.name);
    add(p.description);
    add(p.categoryId ? std::to_string(*p.categoryId) : "");
    add(p.supplierId ? std::to_string(*p.supplierId) : "");
    add(p.unitPrice.toString());
    add(std::to_string(p.reorderLevel));
    if (p.ammunition)
    {
        add(p.ammunition->manufacturer);
        add(p.ammunition->caliber);
        add(p.ammunition->productType);
        add(p.ammunition->packagingUnit);
        add(std::to_string(p.ammunition->unitsPerPackage));
        add(p.ammunition->supplierReference);
        add(p.ammunition->documentationReference);
        add(p.ammunition->storageLocation);
        add(p.ammunition->regulatoryClassification);
    }
    else
    {
        add("");
    }
    return std::to_string(hash);
}
