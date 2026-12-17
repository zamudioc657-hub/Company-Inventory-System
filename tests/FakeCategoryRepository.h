#pragma once

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <string>

#include "data/ICategoryRepository.h"

class FakeCategoryRepository : public ICategoryRepository
{
public:
    std::map<int, Category> categories;
    int nextId = 1;
    int createCalls = 0;
    int updateCalls = 0;

    int create(const Category& category) override
    {
        ++createCalls;
        Category stored = category;
        stored.id = nextId++;
        categories.emplace(stored.id, stored);
        return stored.id;
    }

    std::vector<Category> getAll(bool includeInactive) override
    {
        std::vector<Category> result;
        for (const auto& [id, category] : categories)
            if (includeInactive || category.active)
                result.push_back(category);
        return result;
    }

    std::optional<Category> getById(int id) override
    {
        const auto found = categories.find(id);
        if (found == categories.end())
            return std::nullopt;
        return found->second;
    }

    void update(const Category& category) override
    {
        ++updateCalls;
        categories.at(category.id) = category;
    }

    void deactivate(int id) override { categories.at(id).active = false; }

    bool nameExists(const std::string& name, int excludeId) override
    {
        const auto normalize = [](std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(),
                           [](unsigned char ch)
                           { return static_cast<char>(std::tolower(ch)); });
            return value;
        };
        const std::string normalized = normalize(name);
        return std::any_of(categories.begin(), categories.end(),
                           [&](const auto& entry)
                           {
                               return entry.first != excludeId &&
                                      normalize(entry.second.name) == normalized;
                           });
    }
};
