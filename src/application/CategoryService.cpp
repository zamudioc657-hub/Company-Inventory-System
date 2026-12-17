#include "application/CategoryService.h"

#include "application/ServiceErrors.h"

namespace
{
    constexpr size_t kMaxName = 100;
    constexpr size_t kMaxDescription = 65535;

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

CategoryService::CategoryService(ICategoryRepository& repository)
    : m_repository(repository)
{
}

void CategoryService::validate(Category& category)
{
    category.name = trim(category.name);
    category.description = trim(category.description);

    if (category.name.empty())
        throw ValidationError("Category name is required.");
    if (category.name.size() > kMaxName)
        throw ValidationError("Category name must be at most 100 characters.");
    if (category.description.size() > kMaxDescription)
        throw ValidationError("Category description is too long.");
    if (m_repository.nameExists(category.name, category.id))
        throw ValidationError("A category with this name already exists.");
}

std::vector<Category> CategoryService::listCategories(bool includeInactive)
{
    return m_repository.getAll(includeInactive);
}

Category CategoryService::getCategory(int id)
{
    const auto category = m_repository.getById(id);
    if (!category)
        throw NotFoundError("Category not found.");
    return *category;
}

Category CategoryService::createCategory(Category category)
{
    category.id = 0;
    category.active = true;
    category.productCount = 0;
    validate(category);
    return getCategory(m_repository.create(category));
}

Category CategoryService::updateCategory(Category category)
{
    const Category existing = getCategory(category.id);
    category.active = existing.active;
    category.productCount = existing.productCount;
    validate(category);
    m_repository.update(category);
    return getCategory(category.id);
}

void CategoryService::deactivateCategory(int id)
{
    getCategory(id);
    m_repository.deactivate(id);
}
