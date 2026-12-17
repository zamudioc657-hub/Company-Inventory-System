#pragma once

#include <optional>
#include <string>
#include <vector>

#include "domain/Supplier.h"

class ISupplierRepository
{
public:
    virtual ~ISupplierRepository() = default;

    virtual int create(const Supplier& supplier) = 0;
    virtual std::vector<Supplier> getAll(bool includeInactive) = 0;
    virtual std::optional<Supplier> getById(int id) = 0;
    virtual void update(const Supplier& supplier) = 0;
    virtual void deactivate(int id) = 0;
    virtual bool nameExists(const std::string& name, int excludeId) = 0;
};
