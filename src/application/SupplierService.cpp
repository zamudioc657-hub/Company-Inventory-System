#include "application/SupplierService.h"

#include "application/ServiceErrors.h"

namespace
{
    constexpr size_t kMaxName = 150;
    constexpr size_t kMaxContactName = 100;
    constexpr size_t kMaxEmail = 150;
    constexpr size_t kMaxPhone = 50;
    constexpr size_t kMaxAddress = 65535;

    std::string trim(const std::string& value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }
}

SupplierService::SupplierService(ISupplierRepository& repository)
    : m_repository(repository)
{
}

void SupplierService::validate(Supplier& supplier)
{
    supplier.name = trim(supplier.name);
    supplier.contactName = trim(supplier.contactName);
    supplier.email = trim(supplier.email);
    supplier.phone = trim(supplier.phone);
    supplier.address = trim(supplier.address);

    if (supplier.name.empty())
        throw ValidationError("Supplier name is required.");
    if (supplier.name.size() > kMaxName)
        throw ValidationError("Supplier name must be at most 150 characters.");
    if (supplier.contactName.size() > kMaxContactName)
        throw ValidationError(
            "Contact name must be at most 100 characters.");
    if (supplier.email.size() > kMaxEmail)
        throw ValidationError("Email must be at most 150 characters.");
    if (supplier.phone.size() > kMaxPhone)
        throw ValidationError("Phone must be at most 50 characters.");
    if (supplier.address.size() > kMaxAddress)
        throw ValidationError("Address is too long.");
    if (m_repository.nameExists(supplier.name, supplier.id))
        throw ValidationError("A supplier with this name already exists.");
}

std::vector<Supplier> SupplierService::listSuppliers(bool includeInactive)
{
    return m_repository.getAll(includeInactive);
}

Supplier SupplierService::getSupplier(int id)
{
    const auto supplier = m_repository.getById(id);
    if (!supplier)
        throw NotFoundError("Supplier not found.");
    return *supplier;
}

Supplier SupplierService::createSupplier(Supplier supplier)
{
    supplier.id = 0;
    supplier.active = true;
    validate(supplier);
    return getSupplier(m_repository.create(supplier));
}

Supplier SupplierService::updateSupplier(Supplier supplier)
{
    const Supplier existing = getSupplier(supplier.id);
    supplier.active = existing.active;
    validate(supplier);
    m_repository.update(supplier);
    return getSupplier(supplier.id);
}

void SupplierService::deactivateSupplier(int id)
{
    getSupplier(id);
    m_repository.deactivate(id);
}
