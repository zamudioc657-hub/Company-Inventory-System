#include <doctest/doctest.h>

#include "FakeCategoryRepository.h"
#include "application/CategoryService.h"
#include "application/ServiceErrors.h"

TEST_CASE("createCategory trims and stores a valid category")
{
    FakeCategoryRepository repository;
    CategoryService service(repository);
    Category category;
    category.name = "  Furniture ";
    category.description = "  Desks and chairs  ";
    category.active = false;
    category.productCount = 8;

    const Category created = service.createCategory(category);
    CHECK(created.id == 1);
    CHECK(created.name == "Furniture");
    CHECK(created.description == "Desks and chairs");
    CHECK(created.active);
    CHECK(created.productCount == 0);
    CHECK(repository.createCalls == 1);
}

TEST_CASE("createCategory rejects empty, long and duplicate names")
{
    FakeCategoryRepository repository;
    CategoryService service(repository);
    Category category;

    CHECK_THROWS_WITH_AS(service.createCategory(category),
                         "Category name is required.", ValidationError);
    category.name = std::string(101, 'x');
    CHECK_THROWS_WITH_AS(
        service.createCategory(category),
        "Category name must be at most 100 characters.", ValidationError);
    CHECK(repository.createCalls == 0);

    category.name = "Furniture";
    service.createCategory(category);
    category.name = " furniture ";
    CHECK_THROWS_WITH_AS(
        service.createCategory(category),
        "A category with this name already exists.", ValidationError);
    CHECK(repository.createCalls == 1);
}

TEST_CASE("updateCategory edits text while preserving state and product count")
{
    FakeCategoryRepository repository;
    CategoryService service(repository);
    Category original;
    original.name = "Furniture";
    const Category created = service.createCategory(original);
    repository.categories.at(created.id).productCount = 3;
    repository.categories.at(created.id).active = false;

    Category edit;
    edit.id = created.id;
    edit.name = "Office furniture";
    edit.description = "Desks";
    const Category updated = service.updateCategory(edit);

    CHECK(updated.name == "Office furniture");
    CHECK(updated.description == "Desks");
    CHECK_FALSE(updated.active);
    CHECK(updated.productCount == 3);
    CHECK(repository.updateCalls == 1);
}

TEST_CASE("updateCategory rejects duplicate names and unknown ids")
{
    FakeCategoryRepository repository;
    CategoryService service(repository);
    Category first;
    first.name = "Furniture";
    service.createCategory(first);
    Category second;
    second.name = "Electronics";
    second = service.createCategory(second);

    second.name = " furniture ";
    CHECK_THROWS_WITH_AS(
        service.updateCategory(second),
        "A category with this name already exists.", ValidationError);
    second.id = 99;
    CHECK_THROWS_WITH_AS(service.updateCategory(second),
                         "Category not found.", NotFoundError);
    CHECK(repository.updateCalls == 0);
}

TEST_CASE("deactivateCategory keeps the category and its product assignments")
{
    FakeCategoryRepository repository;
    CategoryService service(repository);
    Category category;
    category.name = "Furniture";
    const Category created = service.createCategory(category);
    repository.categories.at(created.id).productCount = 2;

    service.deactivateCategory(created.id);

    CHECK_FALSE(service.getCategory(created.id).active);
    CHECK(service.getCategory(created.id).productCount == 2);
    CHECK(service.listCategories(false).empty());
    CHECK(service.listCategories(true).size() == 1);
}

TEST_CASE("category operations report nonexistent ids")
{
    FakeCategoryRepository repository;
    CategoryService service(repository);
    Category category;
    category.id = 77;

    CHECK_THROWS_WITH_AS(service.getCategory(77),
                         "Category not found.", NotFoundError);
    CHECK_THROWS_WITH_AS(service.updateCategory(category),
                         "Category not found.", NotFoundError);
    CHECK_THROWS_WITH_AS(service.deactivateCategory(77),
                         "Category not found.", NotFoundError);
}
