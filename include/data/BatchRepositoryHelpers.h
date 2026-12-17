#pragma once

#include <mariadb/conncpp.hpp>

#include <memory>
#include <stdexcept>

#include "domain/InventoryBatch.h"

inline long long insertStockBatch(
    sql::Connection& connection, int productId, int quantity,
    const StockBatchDetails& batch)
{
    std::unique_ptr<sql::PreparedStatement> insert(
        connection.prepareStatement(
            "INSERT INTO stock_batches "
            "(product_id, batch_number, manufacturing_date, expiration_date, "
            "received_quantity, remaining_quantity, supplier_reference) "
            "VALUES (?, ?, ?, ?, ?, ?, ?)"));
    insert->setInt(1, productId);
    insert->setString(2, batch.batchNumber);
    if (batch.manufacturingDate.empty())
        insert->setNull(3, sql::Types::DATE);
    else
        insert->setString(3, batch.manufacturingDate);
    if (batch.expirationDate.empty())
        insert->setNull(4, sql::Types::DATE);
    else
        insert->setString(4, batch.expirationDate);
    insert->setInt(5, quantity);
    insert->setInt(6, quantity);
    if (batch.supplierReference.empty())
        insert->setNull(7, sql::Types::VARCHAR);
    else
        insert->setString(7, batch.supplierReference);
    insert->executeUpdate();

    std::unique_ptr<sql::Statement> idStatement(connection.createStatement());
    std::unique_ptr<sql::ResultSet> idResult(
        idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
    if (!idResult->next())
        throw std::runtime_error("Could not read the new stock batch id.");
    return idResult->getInt64(1);
}

inline void linkMovementToBatch(sql::Connection& connection,
                                long long movementId, long long batchId,
                                int quantity)
{
    std::unique_ptr<sql::PreparedStatement> insert(
        connection.prepareStatement(
            "INSERT INTO stock_batch_allocations "
            "(movement_id, batch_id, quantity) VALUES (?, ?, ?)"));
    insert->setInt64(1, movementId);
    insert->setInt64(2, batchId);
    insert->setInt(3, quantity);
    insert->executeUpdate();
}
