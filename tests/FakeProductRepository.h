#pragma once

#include <algorithm>
#include <map>

#include "data/IProductRepository.h"

// In-memory repository for tests (no database needed).
class FakeProductRepository : public IProductRepository
{
public:
    std::map<int, Product> products;
    std::vector<Category> categories{{1, "Furniture"}, {2, "Electronics"}};
    std::vector<int> activeSuppliers{1, 2};
    int nextId = 1;
    int createCalls = 0;
    int updateCalls = 0;

    int create(const Product& p) override
    {
        ++createCalls;
        Product copy = p;
        copy.id = nextId++;
        products[copy.id] = copy;
        return copy.id;
    }

    std::vector<Product> getAll(bool includeInactive) override
    {
        std::vector<Product> out;
        for (auto& [id, p] : products)
            if (includeInactive || p.active)
                out.push_back(p);
        return out;
    }

    std::optional<Product> getById(int id) override
    {
        auto it = products.find(id);
        if (it == products.end())
            return std::nullopt;
        Product p = it->second;
        if (p.categoryId)
            for (auto& c : categories)
                if (c.id == *p.categoryId)
                    p.categoryName = c.name;
        return p;
    }

    void update(const Product& p) override
    {
        ++updateCalls;
        auto& stored = products.at(p.id);
        if (!p.expectedRevision.empty() &&
            p.expectedRevision != editRevision(stored))
            throw ConstraintViolation(kProductChanged);
        int quantity = stored.quantity; // update() never changes stock
        stored = p;
        stored.quantity = quantity;
    }

    void deactivate(int id) override { products.at(id).active = false; }
    void activate(int id) override { products.at(id).active = true; }

    bool skuExists(const std::string& sku, int excludeId) override
    {
        return std::any_of(products.begin(), products.end(), [&](auto& kv)
                           { return kv.second.sku == sku && kv.first != excludeId; });
    }

    bool categoryExists(int id) override
    {
        return std::any_of(categories.begin(), categories.end(),
                           [&](auto& c) { return c.id == id; });
    }

    bool activeSupplierExists(int id) override
    {
        return std::find(activeSuppliers.begin(), activeSuppliers.end(), id) !=
               activeSuppliers.end();
    }

    std::vector<Category> getCategories() override { return categories; }
};
