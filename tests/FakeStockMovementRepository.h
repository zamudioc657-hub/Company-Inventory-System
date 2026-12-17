#pragma once

#include <algorithm>
#include <map>
#include <mutex>
#include <stdexcept>
#include <vector>

#include "data/IStockMovementRepository.h"

class FakeStockMovementRepository : public IStockMovementRepository
{
public:
    struct ProductState
    {
        std::string name;
        std::string sku;
        int quantity{};
        bool active{true};
    };

    std::map<int, ProductState> products;
    std::vector<StockMovement> movements;
    std::vector<InventoryBatch> batches;
    bool failInsert = false;
    std::optional<AmmunitionIssuance> lastIssuance;

    StockMovement recordMovement(
        int productId, MovementType type, int quantity,
        const std::string& referenceNumber, const std::string& notes,
        const StockBatchDetails& batch,
        const std::optional<int>& expectedQuantity,
        const std::optional<AmmunitionIssuance>& issuance) override
    {
        lastIssuance = issuance;
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = products.find(productId);
        if (found == products.end())
            throw std::runtime_error("Product not found.");
        if (!found->second.active)
            throw std::runtime_error("Product is inactive.");

        ProductState& product = found->second;
        if (expectedQuantity && *expectedQuantity != product.quantity)
            throw std::runtime_error("Stock changed.");
        int delta = 0;
        long long newQuantity = product.quantity;
        if (type == MovementType::StockIn)
        {
            delta = quantity;
            newQuantity += quantity;
        }
        else if (type == MovementType::StockOut)
        {
            if (quantity > product.quantity)
                throw std::runtime_error("Insufficient stock available.");
            delta = -quantity;
            newQuantity -= quantity;
        }
        else
        {
            delta = quantity - product.quantity;
            newQuantity = quantity;
            if (delta == 0)
                throw std::runtime_error(
                    "Adjustment must change the current stock quantity.");
        }
        if (newQuantity > 2147483647LL)
            throw std::runtime_error("Stock quantity is out of range.");
        if (failInsert)
            throw std::runtime_error("Movement insert failed.");

        StockMovement movement;
        movement.id = static_cast<int>(movements.size()) + 1;
        movement.productId = productId;
        movement.productName = product.name;
        movement.sku = product.sku;
        movement.type = type;
        movement.quantityChange = delta;
        movement.referenceNumber = referenceNumber;
        movement.notes = notes;
        if (type == MovementType::StockIn && !batch.batchNumber.empty())
        {
            InventoryBatch storedBatch;
            storedBatch.id = static_cast<int>(batches.size()) + 1;
            storedBatch.productId = productId;
            storedBatch.productName = product.name;
            storedBatch.sku = product.sku;
            storedBatch.details = batch;
            storedBatch.receivedQuantity = quantity;
            storedBatch.remainingQuantity = quantity;
            batches.push_back(storedBatch);
            movement.batchDetails = batch.batchNumber;
        }
        product.quantity = static_cast<int>(newQuantity);
        movements.push_back(movement);
        return movement;
    }

    std::vector<StockMovement> getByProduct(int productId) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<StockMovement> result;
        for (auto it = movements.rbegin(); it != movements.rend(); ++it)
            if (it->productId == productId)
                result.push_back(*it);
        return result;
    }

    std::vector<StockMovement> getRecent() override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<StockMovement> result(movements.rbegin(), movements.rend());
        if (result.size() > 200)
            result.resize(200);
        return result;
    }

    std::vector<InventoryBatch> getBatches(int productId) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<InventoryBatch> result;
        for (const InventoryBatch& batch : batches)
            if (productId == 0 || batch.productId == productId)
                result.push_back(batch);
        return result;
    }

    int quantity(int productId)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return products.at(productId).quantity;
    }

    size_t movementCount()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return movements.size();
    }

private:
    std::mutex m_mutex;
};
