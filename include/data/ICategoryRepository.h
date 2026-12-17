#pragma once

#include <optional>
#include <string>
#include <vector>

#include "domain/Category.h"

class ICategoryRepository
{
public:
    virtual ~ICategoryRepository() = default;

    virtual int create(const Category& category) = 0;
    virtual std::vector<Category> getAll(bool includeInactive) = 0;
    virtual std::optional<Category> getById(int id) = 0;
    virtual void update(const Category& category) = 0;
    virtual void deactivate(int id) = 0;
    virtual bool nameExists(const std::string& name, int excludeId) = 0;
};
