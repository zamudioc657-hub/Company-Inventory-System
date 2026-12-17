#pragma once

#include <vector>

#include "data/ICategoryRepository.h"

class CategoryService
{
public:
    explicit CategoryService(ICategoryRepository& repository);

    std::vector<Category> listCategories(bool includeInactive);
    Category getCategory(int id);
    Category createCategory(Category category);
    Category updateCategory(Category category);
    void deactivateCategory(int id);

private:
    void validate(Category& category);

    ICategoryRepository& m_repository;
};
