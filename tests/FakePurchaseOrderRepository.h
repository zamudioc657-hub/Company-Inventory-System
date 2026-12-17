#pragma once

#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

#include "data/IPurchaseOrderRepository.h"

class FakePurchaseOrderRepository : public IPurchaseOrderRepository
{
public:
    std::map<int, PurchaseOrder> orders;
    int nextId = 1;

    PurchaseOrder create(const PurchaseOrder& order) override
    {
        PurchaseOrder stored = order;
        stored.id = nextId++;
        stored.supplierName = "Acme Supplies";
        stored.createdByName = "Admin";
        stored.history.push_back(
            {PurchaseOrderStatus::Pending, "Admin", "now", ""});
        orders.emplace(stored.id, stored);
        return stored;
    }

    std::vector<PurchaseOrder> getAll() override
    {
        std::vector<PurchaseOrder> result;
        for (const auto& [id, order] : orders)
            result.push_back(order);
        return result;
    }

    std::optional<PurchaseOrder> getById(int id) override
    {
        const auto found = orders.find(id);
        if (found == orders.end())
            return std::nullopt;
        return found->second;
    }

    PurchaseOrder approve(int id, int userId) override
    {
        return transition(id, PurchaseOrderStatus::Pending,
                          PurchaseOrderStatus::Approved, userId, "");
    }

    PurchaseOrder receive(
        int id, int userId,
        const std::map<int, StockBatchDetails>&) override
    {
        return transition(id, PurchaseOrderStatus::Approved,
                          PurchaseOrderStatus::Received, userId, "");
    }

    PurchaseOrder cancel(int id, int userId, const std::string& note) override
    {
        auto found = orders.find(id);
        if (found == orders.end())
            throw std::runtime_error("Purchase order not found.");
        if (found->second.status != PurchaseOrderStatus::Pending &&
            found->second.status != PurchaseOrderStatus::Approved)
            throw std::runtime_error(
                "Only pending or approved purchase orders can be cancelled.");
        found->second.status = PurchaseOrderStatus::Cancelled;
        found->second.history.push_back(
            {PurchaseOrderStatus::Cancelled, std::to_string(userId), "now", note});
        return found->second;
    }

private:
    PurchaseOrder transition(int id, PurchaseOrderStatus expected,
                             PurchaseOrderStatus next, int userId,
                             const std::string& note)
    {
        auto found = orders.find(id);
        if (found == orders.end())
            throw std::runtime_error("Purchase order not found.");
        if (found->second.status != expected)
            throw std::runtime_error("Purchase order status transition rejected.");
        found->second.status = next;
        found->second.history.push_back(
            {next, std::to_string(userId), "now", note});
        return found->second;
    }
};
