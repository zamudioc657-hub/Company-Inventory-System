#include <doctest/doctest.h>

#include "FakeProductRepository.h"
#include "application/ProductService.h"

namespace
{
    Product validProduct()
    {
        Product p;
        p.sku = "CHR-001";
        p.name = "Office Chair";
        p.unitPrice = *Money::parse("2500.00");
        p.quantity = 5;
        p.reorderLevel = 2;
        return p;
    }
}

TEST_CASE("createProduct stores a valid product and returns it")
{
    FakeProductRepository repo;
    ProductService service(repo);

    Product created = service.createProduct(validProduct());
    CHECK(created.id == 1);
    CHECK(created.sku == "CHR-001");
    CHECK(created.active);
    CHECK(created.quantity == 5);
    CHECK(repo.createCalls == 1);
}

TEST_CASE("createProduct trims whitespace")
{
    FakeProductRepository repo;
    ProductService service(repo);

    Product p = validProduct();
    p.sku = "  CHR-001 ";
    p.name = "\tOffice Chair  ";
    Product created = service.createProduct(p);
    CHECK(created.sku == "CHR-001");
    CHECK(created.name == "Office Chair");
}

TEST_CASE("createProduct rejects invalid input without touching the repository")
{
    FakeProductRepository repo;
    ProductService service(repo);

    auto rejects = [&](auto mutate, const char* message)
    {
        Product p = validProduct();
        mutate(p);
        CHECK_THROWS_WITH_AS(service.createProduct(p), message, ValidationError);
        CHECK(repo.createCalls == 0);
    };

    rejects([](Product& p) { p.sku = ""; }, "Product SKU is required.");
    rejects([](Product& p) { p.sku = "   "; }, "Product SKU is required.");
    rejects([](Product& p) { p.name = ""; }, "Product name is required.");
    rejects([](Product& p) { p.unitPrice = Money::fromCents(-1); },
            "Product price cannot be negative.");
    rejects([](Product& p) { p.reorderLevel = -1; },
            "Reorder level cannot be negative.");
    rejects([](Product& p) { p.quantity = -1; }, "Quantity cannot be negative.");
    rejects([](Product& p) { p.sku = std::string(51, 'x'); },
            "Product SKU must be at most 50 characters.");
    rejects([](Product& p) { p.name = std::string(151, 'x'); },
            "Product name must be at most 150 characters.");
    rejects([](Product& p) { p.unitPrice = Money::fromCents(1'000'000'000'000); },
            "Product price is too large.");
    rejects([](Product& p) { p.categoryId = 99; },
            "The selected category does not exist.");
}

TEST_CASE("createProduct accepts an existing category")
{
    FakeProductRepository repo;
    ProductService service(repo);

    Product p = validProduct();
    p.categoryId = 1;
    Product created = service.createProduct(p);
    CHECK(created.categoryName == "Furniture");
}

TEST_CASE("ammunition products require complete and positive package details")
{
    FakeProductRepository repo;
    ProductService service(repo);
    Product p = validProduct();
    p.quantity = 0;
    p.ammunition = AmmunitionDetails{};

    CHECK_THROWS_WITH_AS(service.createProduct(p),
                         "Ammunition manufacturer is required.",
                         ValidationError);
    CHECK(repo.createCalls == 0);

    p.ammunition->manufacturer = "  Example Arms ";
    p.ammunition->caliber = " 9mm ";
    p.ammunition->productType = "FMJ";
    p.ammunition->packagingUnit = "box";
    p.ammunition->unitsPerPackage = 0;
    CHECK_THROWS_WITH_AS(
        service.createProduct(p),
        "Units per ammunition package must be greater than zero.",
        ValidationError);

    p.ammunition->unitsPerPackage = 50;
    const Product created = service.createProduct(p);
    REQUIRE(created.ammunition);
    CHECK(created.ammunition->manufacturer == "Example Arms");
    CHECK(created.ammunition->caliber == "9mm");
    CHECK(created.ammunition->unitsPerPackage == 50);

    p.quantity = 1;
    p.sku = "AMMO-002";
    CHECK_THROWS_WITH_AS(
        service.createProduct(p),
        "Initial ammunition stock must be zero; record the receipt with a lot number.",
        ValidationError);
}

TEST_CASE("createProduct rejects missing and inactive suppliers")
{
    FakeProductRepository repo;
    ProductService service(repo);
    Product product = validProduct();

    product.supplierId = 99;
    CHECK_THROWS_WITH_AS(
        service.createProduct(product),
        "The selected supplier does not exist or is inactive.",
        ValidationError);
    CHECK(repo.createCalls == 0);

    repo.activeSuppliers.clear();
    product.supplierId = 1;
    CHECK_THROWS_WITH_AS(
        service.createProduct(product),
        "The selected supplier does not exist or is inactive.",
        ValidationError);
    CHECK(repo.createCalls == 0);
}

TEST_CASE("SKU must be unique")
{
    FakeProductRepository repo;
    ProductService service(repo);

    service.createProduct(validProduct());
    CHECK_THROWS_WITH_AS(service.createProduct(validProduct()),
                         "A product with this SKU already exists.",
                         ValidationError);
    CHECK(repo.createCalls == 1);
}

TEST_CASE("createProduct ignores client-supplied id and active flag")
{
    FakeProductRepository repo;
    ProductService service(repo);

    Product p = validProduct();
    p.id = 42;
    p.active = false;
    Product created = service.createProduct(p);
    CHECK(created.id == 1);
    CHECK(created.active);
}

TEST_CASE("updateProduct changes details but never stock or active state")
{
    FakeProductRepository repo;
    ProductService service(repo);
    Product created = service.createProduct(validProduct());

    Product edit = validProduct();
    edit.id = created.id;
    edit.name = "Ergonomic Chair";
    edit.quantity = 999; // must be ignored
    edit.active = false; // must be ignored

    Product updated = service.updateProduct(edit);
    CHECK(updated.name == "Ergonomic Chair");
    CHECK(updated.quantity == 5);
    CHECK(updated.active);
}

TEST_CASE("updateProduct can keep its own SKU but not take another's")
{
    FakeProductRepository repo;
    ProductService service(repo);
    Product a = service.createProduct(validProduct());

    Product other = validProduct();
    other.sku = "TBL-001";
    Product b = service.createProduct(other);

    Product keep = a;
    keep.name = "Renamed";
    CHECK_NOTHROW(service.updateProduct(keep));

    Product clash = b;
    clash.sku = "CHR-001";
    CHECK_THROWS_AS(service.updateProduct(clash), ValidationError);
}

TEST_CASE("updateProduct and deactivateProduct report unknown ids")
{
    FakeProductRepository repo;
    ProductService service(repo);

    Product p = validProduct();
    p.id = 77;
    CHECK_THROWS_AS(service.updateProduct(p), NotFoundError);
    CHECK_THROWS_AS(service.deactivateProduct(77), NotFoundError);
    CHECK_THROWS_AS(service.activateProduct(77), NotFoundError);
    CHECK_THROWS_AS(service.getProduct(77), NotFoundError);
}

TEST_CASE("activateProduct restores an inactive product without removing history")
{
    FakeProductRepository repo;
    ProductService service(repo);
    Product created = service.createProduct(validProduct());
    service.deactivateProduct(created.id);
    service.activateProduct(created.id);

    CHECK(service.getProduct(created.id).active);
    CHECK(service.listProducts(true).size() == 1);
}

TEST_CASE("deactivateProduct soft-deletes: hidden from the default list only")
{
    FakeProductRepository repo;
    ProductService service(repo);
    Product created = service.createProduct(validProduct());

    service.deactivateProduct(created.id);

    CHECK(service.listProducts(false).empty());
    REQUIRE(service.listProducts(true).size() == 1);
    CHECK_FALSE(service.getProduct(created.id).active);
}
