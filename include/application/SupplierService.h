#pragma once

#include <vector>

#include "data/ISupplierRepository.h"

class SupplierService
{
public:
    explicit SupplierService(ISupplierRepository& repository);

    std::vector<Supplier> listSuppliers(bool includeInactive);
    Supplier getSupplier(int id);
    Supplier createSupplier(Supplier supplier);
    Supplier updateSupplier(Supplier supplier);
    void deactivateSupplier(int id);

private:
    void validate(Supplier& supplier);

    ISupplierRepository& m_repository;
};
