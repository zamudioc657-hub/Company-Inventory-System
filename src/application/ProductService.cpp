#include "application/ProductService.h"

namespace
{
    constexpr size_t kMaxSku = 50;
    constexpr size_t kMaxName = 150;
    constexpr size_t kMaxDescription = 65535;
    // DECIMAL(12,2) holds up to 9,999,999,999.99.
    constexpr std::int64_t kMaxCents = 999'999'999'999;

    std::string trim(const std::string& s)
    {
        const char* ws = " \t\r\n";
        size_t b = s.find_first_not_of(ws);
        if (b == std::string::npos)
            return {};
        size_t e = s.find_last_not_of(ws);
        return s.substr(b, e - b + 1);
    }
}

ProductService::ProductService(IProductRepository& repository)
    : m_repository(repository)
{
}

void ProductService::validate(Product& p)
{
    p.sku = trim(p.sku);
    p.name = trim(p.name);
    p.description = trim(p.description);

    if (p.sku.empty())
        throw ValidationError("Product SKU is required.");
    if (p.sku.size() > kMaxSku)
        throw ValidationError("Product SKU must be at most 50 characters.");
    if (p.name.empty())
        throw ValidationError("Product name is required.");
    if (p.name.size() > kMaxName)
        throw ValidationError("Product name must be at most 150 characters.");
    if (p.description.size() > kMaxDescription)
        throw ValidationError("Product description is too long.");

    if (p.unitPrice.cents() < 0)
        throw ValidationError("Product price cannot be negative.");
    if (p.unitPrice.cents() > kMaxCents)
        throw ValidationError("Product price is too large.");
    if (p.quantity < 0)
        throw ValidationError("Quantity cannot be negative.");
    if (p.reorderLevel < 0)
        throw ValidationError("Reorder level cannot be negative.");

    if (p.categoryId && !m_repository.categoryExists(*p.categoryId))
        throw ValidationError("The selected category does not exist.");
    if (p.supplierId && !m_repository.activeSupplierExists(*p.supplierId))
        throw ValidationError(
            "The selected supplier does not exist or is inactive.");

    if (p.ammunition)
    {
        AmmunitionDetails& details = *p.ammunition;
        details.manufacturer = trim(details.manufacturer);
        details.caliber = trim(details.caliber);
        details.productType = trim(details.productType);
        details.packagingUnit = trim(details.packagingUnit);
        details.supplierReference = trim(details.supplierReference);
        details.documentationReference =
            trim(details.documentationReference);
        details.storageLocation = trim(details.storageLocation);
        details.regulatoryClassification =
            trim(details.regulatoryClassification);

        if (details.manufacturer.empty())
            throw ValidationError("Ammunition manufacturer is required.");
        if (details.caliber.empty())
            throw ValidationError("Ammunition caliber is required.");
        if (details.productType.empty())
            throw ValidationError("Ammunition product type is required.");
        if (details.packagingUnit.empty())
            throw ValidationError("Ammunition packaging unit is required.");
        if (details.unitsPerPackage <= 0)
            throw ValidationError(
                "Units per ammunition package must be greater than zero.");
        if (details.manufacturer.size() > 150 ||
            details.caliber.size() > 50 ||
            details.productType.size() > 100 ||
            details.packagingUnit.size() > 30 ||
            details.supplierReference.size() > 100 ||
            details.documentationReference.size() > 255 ||
            details.storageLocation.size() > 100 ||
            details.regulatoryClassification.size() > 100)
            throw ValidationError(
                "An ammunition detail exceeds its maximum length.");
    }

    if (m_repository.skuExists(p.sku, p.id))
        throw ValidationError("A product with this SKU already exists.");
}

std::vector<Product> ProductService::listProducts(bool includeInactive)
{
    return m_repository.getAll(includeInactive);
}

Product ProductService::getProduct(int id)
{
    auto product = m_repository.getById(id);
    if (!product)
        throw NotFoundError("Product not found.");
    return *product;
}

Product ProductService::createProduct(Product product)
{
    product.id = 0;
    product.active = true;
    validate(product);
    if (product.ammunition && product.quantity != 0)
        throw ValidationError(
            "Initial ammunition stock must be zero; record the receipt with "
            "a lot number.");

    int id = m_repository.create(product);
    return getProduct(id);
}

Product ProductService::updateProduct(Product product)
{
    auto existing = m_repository.getById(product.id);
    if (!existing)
        throw NotFoundError("Product not found.");

    // Stock and active state are not editable through this call.
    product.quantity = existing->quantity;
    product.active = existing->active;

    validate(product);
    m_repository.update(product);
    return getProduct(product.id);
}

void ProductService::deactivateProduct(int id)
{
    if (!m_repository.getById(id))
        throw NotFoundError("Product not found.");
    m_repository.deactivate(id);
}

void ProductService::activateProduct(int id)
{
    if (!m_repository.getById(id))
        throw NotFoundError("Product not found.");
    m_repository.activate(id);
}

std::vector<Category> ProductService::listCategories()
{
    return m_repository.getCategories();
}
