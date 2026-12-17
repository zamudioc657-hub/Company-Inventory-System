#include "data/StockMovementRepository.h"

#include <mariadb/conncpp.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <memory>
#include <vector>

#include "data/BatchRepositoryHelpers.h"
#include "data/ConcurrencyErrors.h"
#include "data/DatabaseConnection.h"
#include "data/RepositoryErrors.h"

namespace
{
    const char* typeName(MovementType type)
    {
        switch (type)
        {
            case MovementType::StockIn: return "IN";
            case MovementType::StockOut: return "OUT";
            case MovementType::Adjustment: return "ADJUSTMENT";
        }
        throw ConstraintViolation("Movement type is invalid.");
    }

    MovementType movementType(const std::string& value)
    {
        if (value == "IN") return MovementType::StockIn;
        if (value == "OUT") return MovementType::StockOut;
        if (value == "ADJUSTMENT") return MovementType::Adjustment;
        throw DatabaseError("Database contains an unknown movement type.");
    }

    [[noreturn]] void translate(sql::SQLException& error)
    {
        throwIfConcurrencyConflict(error.getErrorCode());
        if (error.getErrorCode() == 1452)
            throw ConstraintViolation("Product not found.");
        if (error.getErrorCode() == 4025 || error.getErrorCode() == 3819)
            throw ConstraintViolation(
                "The stock movement violates a database constraint.");
        throw DatabaseError(std::string("Database error: ") + error.what());
    }

    template <class F>
    auto guarded(F&& operation) -> decltype(operation())
    {
        try
        {
            return operation();
        }
        catch (sql::SQLException& error)
        {
            translate(error);
        }
    }

    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }

    StockMovement readMovement(sql::ResultSet& result)
    {
        StockMovement movement;
        movement.id = result.getInt(1);
        movement.productId = result.getInt(2);
        movement.productName = str(result.getString(3));
        movement.sku = str(result.getString(4));
        movement.type = movementType(str(result.getString(5)));
        movement.quantityChange = result.getInt(6);
        movement.referenceNumber = str(result.getString(7));
        movement.notes = str(result.getString(8));
        movement.batchDetails = str(result.getString(9));
        movement.createdAt = str(result.getString(10));
        return movement;
    }

    constexpr const char* kSelectMovement =
        "SELECT m.movement_id, m.product_id, p.product_name, p.sku, "
        "m.movement_type, m.quantity_change, m.reference_no, m.notes, "
        "COALESCE((SELECT GROUP_CONCAT(CONCAT(b.batch_number, ' x', "
        "a.quantity) ORDER BY b.expiration_date IS NULL, "
        "b.expiration_date, b.batch_id SEPARATOR ', ') "
        "FROM stock_batch_allocations a "
        "JOIN stock_batches b ON b.batch_id = a.batch_id "
        "WHERE a.movement_id = m.movement_id), ''), "
        "DATE_FORMAT(m.created_at, '%Y-%m-%d %H:%i:%s') "
        "FROM stock_movements m "
        "JOIN products p ON p.product_id = m.product_id ";

    void rollbackAndRestore(sql::Connection& connection,
                            std::exception_ptr failure)
    {
        try
        {
            connection.rollback();
        }
        catch (const sql::SQLException& error)
        {
            throw DatabaseError(std::string("Stock transaction rollback failed: ") +
                                error.what());
        }

        try
        {
            connection.setAutoCommit(true);
        }
        catch (const sql::SQLException& error)
        {
            throw DatabaseError(
                std::string("Could not restore database transaction mode: ") +
                error.what());
        }
        std::rethrow_exception(failure);
    }
}

StockMovementRepository::StockMovementRepository(DatabaseConnection& db)
    : m_db(db)
{
}

StockMovement StockMovementRepository::recordMovement(
    int productId, MovementType type, int quantity,
    const std::string& referenceNumber, const std::string& notes,
    const StockBatchDetails& batch,
    const std::optional<int>& expectedQuantity,
    const std::optional<AmmunitionIssuance>& issuance)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);

        try
        {
            int currentQuantity = 0;
            std::string productName;
            std::string sku;
            bool productActive = false;
            {
                std::unique_ptr<sql::PreparedStatement> lockProduct(
                    connection.prepareStatement(
                        "SELECT product_name, sku, quantity, is_active "
                        "FROM products WHERE product_id = ? FOR UPDATE"));
                lockProduct->setInt(1, productId);
                std::unique_ptr<sql::ResultSet> product(
                    lockProduct->executeQuery());
                if (!product->next())
                    throw ConstraintViolation("Product not found.");
                productName = str(product->getString(1));
                sku = str(product->getString(2));
                currentQuantity = product->getInt(3);
                productActive = product->getBoolean(4);
            }

            if (!productActive)
                throw ConstraintViolation(
                    "Cannot record stock movements for an inactive product.");
            // Checked under the row lock, so it cannot change before commit.
            if (expectedQuantity && *expectedQuantity != currentQuantity)
                throw ConstraintViolation(
                    "Stock changed from " + std::to_string(*expectedQuantity) +
                    " to " + std::to_string(currentQuantity) +
                    " while you were working. Nothing was saved; check the "
                    "count and submit again.");

            if (issuance)
            {
                if (type != MovementType::StockOut)
                    throw ConstraintViolation(
                        "An ammunition issuance requires a stock out movement.");
                {
                    std::unique_ptr<sql::PreparedStatement> ammunition(
                        connection.prepareStatement(
                            "SELECT 1 FROM ammunition_details "
                            "WHERE product_id = ?"));
                    ammunition->setInt(1, productId);
                    std::unique_ptr<sql::ResultSet> found(
                        ammunition->executeQuery());
                    if (!found->next())
                        throw ConstraintViolation(
                            "Only ammunition products can be issued.");
                }
                if (issuance->customerId)
                {
                    std::unique_ptr<sql::PreparedStatement> customer(
                        connection.prepareStatement(
                            "SELECT 1 FROM customers WHERE customer_id = ?"));
                    customer->setInt(1, *issuance->customerId);
                    std::unique_ptr<sql::ResultSet> found(
                        customer->executeQuery());
                    if (!found->next())
                        throw ConstraintViolation("Customer not found.");
                }
                if (issuance->transactionId)
                {
                    std::unique_ptr<sql::PreparedStatement> transaction(
                        connection.prepareStatement(
                            "SELECT customer_id FROM customer_transactions "
                            "WHERE transaction_id = ?"));
                    transaction->setInt64(1, *issuance->transactionId);
                    std::unique_ptr<sql::ResultSet> found(
                        transaction->executeQuery());
                    if (!found->next())
                        throw ConstraintViolation("Transaction not found.");
                    if (issuance->customerId &&
                        found->getInt(1) != *issuance->customerId)
                        throw ConstraintViolation(
                            "The transaction belongs to a different customer.");
                }
            }

            std::vector<StockBatchBalance> batches;
            long long trackedQuantity = 0;
            if (type != MovementType::StockIn)
            {
                std::unique_ptr<sql::PreparedStatement> batchQuery(
                    connection.prepareStatement(
                        "SELECT batch_id, remaining_quantity, "
                        "(expiration_date IS NOT NULL AND "
                        "expiration_date < CURRENT_DATE) "
                        "FROM stock_batches WHERE product_id = ? "
                        "AND remaining_quantity > 0 "
                        "ORDER BY expiration_date IS NULL, expiration_date, "
                        "batch_id FOR UPDATE"));
                batchQuery->setInt(1, productId);
                std::unique_ptr<sql::ResultSet> batchResult(
                    batchQuery->executeQuery());
                while (batchResult->next())
                {
                    StockBatchBalance batchBalance{
                        batchResult->getInt64(1), batchResult->getInt(2),
                        batchResult->getBoolean(3)};
                    trackedQuantity += batchBalance.remaining;
                    batches.push_back(batchBalance);
                }
                if (trackedQuantity > currentQuantity)
                    throw ConstraintViolation(
                        "Tracked batch quantities exceed the product stock.");
            }

            long long newQuantity = currentQuantity;
            int delta = 0;
            std::vector<StockBatchAllocation> batchAllocations;
            const int untrackedQuantity =
                static_cast<int>(currentQuantity - trackedQuantity);
            if (type == MovementType::StockIn)
            {
                delta = quantity;
                newQuantity += quantity;
            }
            else if (type == MovementType::StockOut)
            {
                const StockBatchAllocationPlan plan =
                    planStockBatchAllocation(
                        batches, quantity, untrackedQuantity, false, true);
                if (!plan.complete)
                    throw ConstraintViolation(
                        "Insufficient non-expired stock available.");
                batchAllocations = plan.batches;
                delta = -quantity;
                newQuantity -= quantity;
            }
            else if (type == MovementType::Adjustment)
            {
                delta = quantity - currentQuantity;
                newQuantity = quantity;
                if (delta == 0)
                    throw ConstraintViolation(
                        "Adjustment must change the current stock quantity.");
                if (delta < 0)
                {
                    const StockBatchAllocationPlan plan =
                        planStockBatchAllocation(
                            batches, -delta, untrackedQuantity, true, false);
                    if (!plan.complete)
                        throw ConstraintViolation(
                            "Adjustment exceeds the current stock quantity.");
                    batchAllocations = plan.batches;
                }
            }
            else
            {
                throw ConstraintViolation("Movement type is invalid.");
            }

            if (newQuantity < 0 ||
                newQuantity > std::numeric_limits<int>::max())
                throw ConstraintViolation(
                    "The resulting stock quantity is out of range.");

            {
                std::unique_ptr<sql::PreparedStatement> updateProduct(
                    connection.prepareStatement(
                        "UPDATE products SET quantity = ? "
                        "WHERE product_id = ?"));
                updateProduct->setInt(1, static_cast<int>(newQuantity));
                updateProduct->setInt(2, productId);
                if (updateProduct->executeUpdate() != 1)
                    throw ConstraintViolation("Product not found.");
            }

            {
                std::unique_ptr<sql::PreparedStatement> insertMovement(
                    connection.prepareStatement(
                        "INSERT INTO stock_movements "
                        "(product_id, movement_type, quantity_change, "
                        "reference_no, notes) VALUES (?, ?, ?, ?, ?)"));
                insertMovement->setInt(1, productId);
                insertMovement->setString(2, typeName(type));
                insertMovement->setInt(3, delta);
                if (referenceNumber.empty())
                    insertMovement->setNull(4, sql::Types::VARCHAR);
                else
                    insertMovement->setString(4, referenceNumber);
                if (notes.empty())
                    insertMovement->setNull(5, sql::Types::VARCHAR);
                else
                    insertMovement->setString(5, notes);
                insertMovement->executeUpdate();
            }

            long long movementId = 0;
            {
                std::unique_ptr<sql::Statement> idStatement(
                    connection.createStatement());
                std::unique_ptr<sql::ResultSet> idResult(
                    idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
                if (!idResult->next())
                    throw DatabaseError(
                        "Could not read the new stock movement id.");
                movementId = idResult->getInt64(1);
            }

            if (type == MovementType::StockIn && !batch.batchNumber.empty())
            {
                const long long batchId =
                    insertStockBatch(connection, productId, quantity, batch);
                linkMovementToBatch(
                    connection, movementId, batchId, quantity);
            }
            else
            {
                for (const StockBatchAllocation& allocation : batchAllocations)
                {
                    std::unique_ptr<sql::PreparedStatement> updateBatch(
                        connection.prepareStatement(
                            "UPDATE stock_batches SET remaining_quantity = "
                            "remaining_quantity - ? WHERE batch_id = ? "
                            "AND remaining_quantity >= ?"));
                    updateBatch->setInt(1, allocation.quantity);
                    updateBatch->setInt64(2, allocation.batchId);
                    updateBatch->setInt(3, allocation.quantity);
                    if (updateBatch->executeUpdate() != 1)
                        throw ConstraintViolation(
                            "A stock batch changed during movement recording.");
                    linkMovementToBatch(
                        connection, movementId, allocation.batchId,
                        allocation.quantity);
                }
            }

            if (issuance)
            {
                // Untracked stock (no batch) cannot be traced to a batch.
                int allocated = 0;
                for (const StockBatchAllocation& allocation : batchAllocations)
                    allocated += allocation.quantity;
                if (allocated != quantity)
                    throw ConstraintViolation(
                        "Ammunition can only be issued from tracked batches.");

                std::unique_ptr<sql::PreparedStatement> insertIssuance(
                    connection.prepareStatement(
                        "INSERT INTO ammunition_issuances "
                        "(customer_id, product_id, transaction_id, "
                        "movement_id, quantity_issued, issuance_type, "
                        "transaction_reference, issued_by, notes) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
                if (issuance->customerId)
                    insertIssuance->setInt(1, *issuance->customerId);
                else
                    insertIssuance->setNull(1, sql::Types::INTEGER);
                insertIssuance->setInt(2, productId);
                if (issuance->transactionId)
                    insertIssuance->setInt64(3, *issuance->transactionId);
                else
                    insertIssuance->setNull(3, sql::Types::BIGINT);
                insertIssuance->setInt64(4, movementId);
                insertIssuance->setInt(5, quantity);
                insertIssuance->setString(6, issuance->type);
                insertIssuance->setString(7, referenceNumber);
                insertIssuance->setInt(8, issuance->issuedBy);
                if (notes.empty())
                    insertIssuance->setNull(9, sql::Types::VARCHAR);
                else
                    insertIssuance->setString(9, notes);
                insertIssuance->executeUpdate();

                long long issuanceId = 0;
                {
                    std::unique_ptr<sql::Statement> idStatement(
                        connection.createStatement());
                    std::unique_ptr<sql::ResultSet> idResult(
                        idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
                    if (!idResult->next())
                        throw DatabaseError(
                            "Could not read the new issuance id.");
                    issuanceId = idResult->getInt64(1);
                }

                for (const StockBatchAllocation& allocation : batchAllocations)
                {
                    std::unique_ptr<sql::PreparedStatement> insertBatch(
                        connection.prepareStatement(
                            "INSERT INTO ammunition_issuance_batches "
                            "(issuance_id, batch_id, quantity_issued) "
                            "VALUES (?, ?, ?)"));
                    insertBatch->setInt64(1, issuanceId);
                    insertBatch->setInt64(2, allocation.batchId);
                    insertBatch->setInt(3, allocation.quantity);
                    insertBatch->executeUpdate();
                }
            }

            connection.commit();
            connection.setAutoCommit(true);

            StockMovement movement;
            movement.id = static_cast<int>(movementId);
            movement.productId = productId;
            movement.productName = std::move(productName);
            movement.sku = std::move(sku);
            movement.type = type;
            movement.quantityChange = delta;
            movement.referenceNumber = referenceNumber;
            movement.notes = notes;
            movement.batchDetails =
                type == MovementType::StockIn && !batch.batchNumber.empty()
                    ? batch.batchNumber
                    : "";
            return movement;
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

std::vector<InventoryBatch> StockMovementRepository::getBatches(int productId)
{
    return guarded([&]
    {
        const std::string query =
            std::string("SELECT b.batch_id, b.product_id, p.product_name, p.sku, "
            "b.batch_number, "
            "COALESCE(DATE_FORMAT(b.manufacturing_date, '%Y-%m-%d'), ''), "
            "COALESCE(DATE_FORMAT(b.expiration_date, '%Y-%m-%d'), ''), "
            "b.received_quantity, b.remaining_quantity, "
            "COALESCE(b.supplier_reference, ''), "
            "DATE_FORMAT(b.received_at, '%Y-%m-%d %H:%i:%s') "
            "FROM stock_batches b JOIN products p ON p.product_id = b.product_id "
            "WHERE b.remaining_quantity > 0 ") +
            (productId > 0 ? "AND b.product_id = ? " : "") +
            "ORDER BY b.expiration_date IS NULL, b.expiration_date, "
            "b.product_id, b.batch_id";
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(query));
        if (productId > 0)
            statement->setInt(1, productId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<InventoryBatch> batches;
        while (result->next())
        {
            InventoryBatch batch;
            batch.id = result->getInt64(1);
            batch.productId = result->getInt(2);
            batch.productName = str(result->getString(3));
            batch.sku = str(result->getString(4));
            batch.details.batchNumber = str(result->getString(5));
            batch.details.manufacturingDate = str(result->getString(6));
            batch.details.expirationDate = str(result->getString(7));
            batch.receivedQuantity = result->getInt(8);
            batch.remainingQuantity = result->getInt(9);
            batch.details.supplierReference = str(result->getString(10));
            batch.receivedAt = str(result->getString(11));
            batches.push_back(std::move(batch));
        }
        return batches;
    });
}

std::vector<StockMovement> StockMovementRepository::getByProduct(int productId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kSelectMovement) +
                "WHERE m.product_id = ? "
                "ORDER BY m.created_at DESC, m.movement_id DESC"));
        statement->setInt(1, productId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<StockMovement> movements;
        while (result->next())
            movements.push_back(readMovement(*result));
        return movements;
    });
}

std::vector<StockMovement> StockMovementRepository::getRecent()
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kSelectMovement) +
                "ORDER BY m.created_at DESC, m.movement_id DESC LIMIT 200"));
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<StockMovement> movements;
        while (result->next())
            movements.push_back(readMovement(*result));
        return movements;
    });
}
