#include <doctest/doctest.h>

#include "FakeSupplierRepository.h"
#include "application/ServiceErrors.h"
#include "application/SupplierService.h"

TEST_CASE("createSupplier trims and stores supplier details")
{
    FakeSupplierRepository repository;
    SupplierService service(repository);
    Supplier supplier;
    supplier.name = "  Acme Parts  ";
    supplier.contactName = "  Alex Smith ";
    supplier.email = " alex@example.test ";
    supplier.phone = " 555-0100 ";
    supplier.address = "  10 Main Street ";
    supplier.active = false;

    const Supplier created = service.createSupplier(supplier);
    CHECK(created.id == 1);
    CHECK(created.name == "Acme Parts");
    CHECK(created.contactName == "Alex Smith");
    CHECK(created.email == "alex@example.test");
    CHECK(created.phone == "555-0100");
    CHECK(created.address == "10 Main Street");
    CHECK(created.active);
}

TEST_CASE("createSupplier validates required, maximum length and duplicate fields")
{
    FakeSupplierRepository repository;
    SupplierService service(repository);
    Supplier supplier;
    CHECK_THROWS_WITH_AS(service.createSupplier(supplier),
                         "Supplier name is required.", ValidationError);
    supplier.name = std::string(151, 'x');
    CHECK_THROWS_WITH_AS(
        service.createSupplier(supplier),
        "Supplier name must be at most 150 characters.", ValidationError);
    CHECK(repository.createCalls == 0);

    supplier.name = "Acme";
    service.createSupplier(supplier);
    supplier.name = " acme ";
    CHECK_THROWS_WITH_AS(
        service.createSupplier(supplier),
        "A supplier with this name already exists.", ValidationError);
    CHECK(repository.createCalls == 1);
}

TEST_CASE("supplier optional field lengths are validated")
{
    FakeSupplierRepository repository;
    SupplierService service(repository);
    Supplier supplier;
    supplier.name = "Acme";

    supplier.contactName = std::string(101, 'x');
    CHECK_THROWS_AS(service.createSupplier(supplier), ValidationError);
    supplier.contactName.clear();
    supplier.email = std::string(151, 'x');
    CHECK_THROWS_AS(service.createSupplier(supplier), ValidationError);
    supplier.email.clear();
    supplier.phone = std::string(51, 'x');
    CHECK_THROWS_AS(service.createSupplier(supplier), ValidationError);
    supplier.phone.clear();
    supplier.address = std::string(65536, 'x');
    CHECK_THROWS_AS(service.createSupplier(supplier), ValidationError);
    CHECK(repository.createCalls == 0);
}

TEST_CASE("updateSupplier edits fields and preserves active status")
{
    FakeSupplierRepository repository;
    SupplierService service(repository);
    Supplier supplier;
    supplier.name = "Acme";
    const Supplier created = service.createSupplier(supplier);
    repository.suppliers.at(created.id).active = false;

    Supplier edit;
    edit.id = created.id;
    edit.name = "Acme Incorporated";
    edit.email = "contact@example.test";
    const Supplier updated = service.updateSupplier(edit);

    CHECK(updated.name == "Acme Incorporated");
    CHECK(updated.email == "contact@example.test");
    CHECK_FALSE(updated.active);
    CHECK(repository.updateCalls == 1);
}

TEST_CASE("supplier updates and deactivation handle duplicates and unknown ids")
{
    FakeSupplierRepository repository;
    SupplierService service(repository);
    Supplier first;
    first.name = "Acme";
    service.createSupplier(first);
    Supplier second;
    second.name = "Globex";
    second = service.createSupplier(second);

    second.name = " acme ";
    CHECK_THROWS_WITH_AS(
        service.updateSupplier(second),
        "A supplier with this name already exists.", ValidationError);
    second.id = 99;
    CHECK_THROWS_WITH_AS(service.updateSupplier(second),
                         "Supplier not found.", NotFoundError);
    CHECK_THROWS_WITH_AS(service.getSupplier(99),
                         "Supplier not found.", NotFoundError);
    CHECK_THROWS_WITH_AS(service.deactivateSupplier(99),
                         "Supplier not found.", NotFoundError);

    service.deactivateSupplier(1);
    CHECK_FALSE(service.getSupplier(1).active);
    CHECK(service.listSuppliers(false).size() == 1);
    CHECK(service.listSuppliers(true).size() == 2);
}
