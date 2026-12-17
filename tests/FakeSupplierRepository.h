#pragma once

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <string>

#include "data/ISupplierRepository.h"

class FakeSupplierRepository : public ISupplierRepository
{
public:
    std::map<int, Supplier> suppliers;
    int nextId = 1;
    int createCalls = 0;
    int updateCalls = 0;

    int create(const Supplier& supplier) override
    {
        ++createCalls;
        Supplier stored = supplier;
        stored.id = nextId++;
        suppliers.emplace(stored.id, stored);
        return stored.id;
    }

    std::vector<Supplier> getAll(bool includeInactive) override
    {
        std::vector<Supplier> result;
        for (const auto& [id, supplier] : suppliers)
            if (includeInactive || supplier.active)
                result.push_back(supplier);
        return result;
    }

    std::optional<Supplier> getById(int id) override
    {
        const auto found = suppliers.find(id);
        if (found == suppliers.end())
            return std::nullopt;
        return found->second;
    }

    void update(const Supplier& supplier) override
    {
        ++updateCalls;
        suppliers.at(supplier.id) = supplier;
    }

    void deactivate(int id) override { suppliers.at(id).active = false; }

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
        return std::any_of(suppliers.begin(), suppliers.end(),
                           [&](const auto& entry)
                           {
                               return entry.first != excludeId &&
                                      normalize(entry.second.name) == normalized;
                           });
    }
};
