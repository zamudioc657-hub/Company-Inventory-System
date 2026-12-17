#include "data/PurchaseOrderRepository.h"

#include <mariadb/conncpp.hpp>

#include <exception>
#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <utility>

#include "application/ServiceErrors.h"
#include "data/BatchRepositoryHelpers.h"
#include "data/ConcurrencyErrors.h"
#include "data/DatabaseConnection.h"
#include "data/RepositoryErrors.h"

namespace
{
    const char* statusName(PurchaseOrderStatus status)
    {
        switch (status)
        {
            case PurchaseOrderStatus::Pending: return "pending";
            case PurchaseOrderStatus::Approved: return "approved";
            case PurchaseOrderStatus::Received: return "received";
            case PurchaseOrderStatus::Cancelled: return "cancelled";
        }
        throw ConstraintViolation("Purchase order status is invalid.");
    }

    PurchaseOrderStatus readStatus(const std::string& value)
    {
        if (value == "pending") return PurchaseOrderStatus::Pending;
        if (value == "approved") return PurchaseOrderStatus::Approved;
        if (value == "received") return PurchaseOrderStatus::Received;
        if (value == "cancelled") return PurchaseOrderStatus::Cancelled;
        throw DatabaseError("Database contains an unknown purchase order status.");
    }

    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }

    [[noreturn]] void translate(sql::SQLException& error)
    {
        throwIfConcurrencyConflict(error.getErrorCode());
        switch (error.getErrorCode())
        {
            case 1062:
                throw ConstraintViolation(
                    "This product already appears on the purchase order.");
            case 1451:
            case 1452:
                throw ConstraintViolation(
                    "The selected supplier, product or user does not exist.");
            case 4025:
            case 3819:
                throw ConstraintViolation(
                    "The purchase order violates a database constraint.");
            default:
                throw DatabaseError(std::string("Database error: ") +
                                    error.what());
        }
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

    [[noreturn]] void rollbackAndRestore(sql::Connection& connection,
                                         std::exception_ptr failure)
    {
        try
        {
            connection.rollback();
        }
        catch (const sql::SQLException& error)
        {
            throw DatabaseError(
                std::string("Purchase order rollback failed: ") +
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

    PurchaseOrder readOrder(sql::Connection& connection, int id,
                            bool includeHistory)
    {
        PurchaseOrder order;
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "SELECT po.purchase_order_id, po.supplier_id, "
                    "s.supplier_name, po.status, po.created_by, "
                    "u.full_name, "
                    "DATE_FORMAT(po.created_at, '%Y-%m-%d %H:%i:%s'), "
                    "DATE_FORMAT(po.updated_at, '%Y-%m-%d %H:%i:%s'), "
                    "COALESCE(po.notes, '') "
                    "FROM purchase_orders po "
                    "JOIN suppliers s ON s.supplier_id = po.supplier_id "
                    "JOIN users u ON u.user_id = po.created_by "
                    "WHERE po.purchase_order_id = ?"));
            statement->setInt(1, id);
            std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
            if (!result->next())
                throw NotFoundError("Purchase order not found.");
            order.id = result->getInt(1);
            order.supplierId = result->getInt(2);
            order.supplierName = str(result->getString(3));
            order.status = readStatus(str(result->getString(4)));
            order.createdBy = result->getInt(5);
            order.createdByName = str(result->getString(6));
            order.createdAt = str(result->getString(7));
            order.updatedAt = str(result->getString(8));
            order.notes = str(result->getString(9));
        }
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "SELECT i.product_id, p.sku, p.product_name, "
                    "i.requested_quantity "
                    "FROM purchase_order_items i "
                    "JOIN products p ON p.product_id = i.product_id "
                    "WHERE i.purchase_order_id = ? "
                    "ORDER BY i.purchase_order_item_id"));
            statement->setInt(1, id);
            std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
            while (result->next())
            {
                PurchaseOrderItem item;
                item.productId = result->getInt(1);
                item.sku = str(result->getString(2));
                item.productName = str(result->getString(3));
                item.requestedQuantity = result->getInt(4);
                order.items.push_back(std::move(item));
            }
        }
        if (includeHistory)
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "SELECT h.status, COALESCE(u.full_name, ''), "
                    "DATE_FORMAT(h.changed_at, '%Y-%m-%d %H:%i:%s'), "
                    "COALESCE(h.note, '') "
                    "FROM purchase_order_status_history h "
                    "LEFT JOIN users u ON u.user_id = h.changed_by "
                    "WHERE h.purchase_order_id = ? "
                    "ORDER BY h.history_id"));
            statement->setInt(1, id);
            std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
            while (result->next())
            {
                PurchaseOrderStatusChange change;
                change.status = readStatus(str(result->getString(1)));
                change.changedBy = str(result->getString(2));
                change.changedAt = str(result->getString(3));
                change.note = str(result->getString(4));
                order.history.push_back(std::move(change));
            }
        }
        return order;
    }

    void insertHistory(sql::Connection& connection, int orderId,
                       PurchaseOrderStatus status, int userId,
                       const std::string& note)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "INSERT INTO purchase_order_status_history "
                "(purchase_order_id, status, changed_by, note) "
                "VALUES (?, ?, ?, ?)"));
        statement->setInt(1, orderId);
        statement->setString(2, statusName(status));
        statement->setInt(3, userId);
        if (note.empty())
            statement->setNull(4, sql::Types::VARCHAR);
        else
            statement->setString(4, note);
        statement->executeUpdate();
    }

    PurchaseOrder transition(sql::Connection& connection, int id, int userId,
                             PurchaseOrderStatus expected,
                             PurchaseOrderStatus next,
                             const std::string& note)
    {
        {
            std::unique_ptr<sql::PreparedStatement> lock(
                connection.prepareStatement(
                    "SELECT status FROM purchase_orders "
                    "WHERE purchase_order_id = ? FOR UPDATE"));
            lock->setInt(1, id);
            std::unique_ptr<sql::ResultSet> result(lock->executeQuery());
            if (!result->next())
                throw NotFoundError("Purchase order not found.");
            const PurchaseOrderStatus current =
                readStatus(str(result->getString(1)));
            if (current != expected)
            {
                if (next == PurchaseOrderStatus::Approved)
                    throw ConstraintViolation(
                        "Only pending purchase orders can be approved.");
                if (next == PurchaseOrderStatus::Received)
                    throw ConstraintViolation(
                        "Only approved purchase orders can be received.");
                throw ConstraintViolation(
                    "Only pending or approved purchase orders can be cancelled.");
            }
        }

        {
            std::unique_ptr<sql::PreparedStatement> update(
                connection.prepareStatement(
                    "UPDATE purchase_orders SET status = ? "
                    "WHERE purchase_order_id = ?"));
            update->setString(1, statusName(next));
            update->setInt(2, id);
            update->executeUpdate();
        }
        insertHistory(connection, id, next, userId, note);
        return readOrder(connection, id, true);
    }
}

PurchaseOrderRepository::PurchaseOrderRepository(DatabaseConnection& db)
    : m_db(db)
{
}

PurchaseOrder PurchaseOrderRepository::create(const PurchaseOrder& order)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);
        try
        {
            {
                std::unique_ptr<sql::PreparedStatement> supplier(
                    connection.prepareStatement(
                        "SELECT supplier_id FROM suppliers "
                        "WHERE supplier_id = ? AND is_active = TRUE FOR UPDATE"));
                supplier->setInt(1, order.supplierId);
                std::unique_ptr<sql::ResultSet> result(
                    supplier->executeQuery());
                if (!result->next())
                    throw ConstraintViolation(
                        "The selected supplier does not exist or is inactive.");
            }
            // Lock products in id order, as receive() does, so two orders
            // sharing products cannot deadlock each other.
            std::vector<PurchaseOrderItem> byProduct = order.items;
            std::sort(byProduct.begin(), byProduct.end(),
                      [](const PurchaseOrderItem& a, const PurchaseOrderItem& b)
                      { return a.productId < b.productId; });
            for (const PurchaseOrderItem& item : byProduct)
            {
                std::unique_ptr<sql::PreparedStatement> product(
                    connection.prepareStatement(
                        "SELECT product_id FROM products "
                        "WHERE product_id = ? AND is_active = TRUE FOR UPDATE"));
                product->setInt(1, item.productId);
                std::unique_ptr<sql::ResultSet> result(product->executeQuery());
                if (!result->next())
                    throw ConstraintViolation(
                        "A selected product does not exist or is inactive.");
            }

            {
                std::unique_ptr<sql::PreparedStatement> insert(
                    connection.prepareStatement(
                        "INSERT INTO purchase_orders "
                        "(supplier_id, status, created_by, notes) "
                        "VALUES (?, 'pending', ?, ?)"));
                insert->setInt(1, order.supplierId);
                insert->setInt(2, order.createdBy);
                if (order.notes.empty())
                    insert->setNull(3, sql::Types::VARCHAR);
                else
                    insert->setString(3, order.notes);
                insert->executeUpdate();
            }

            int orderId = 0;
            {
                std::unique_ptr<sql::Statement> statement(
                    connection.createStatement());
                std::unique_ptr<sql::ResultSet> result(
                    statement->executeQuery("SELECT LAST_INSERT_ID()"));
                if (!result->next())
                    throw DatabaseError(
                        "Could not read the new purchase order id.");
                orderId = result->getInt(1);
            }
            for (const PurchaseOrderItem& item : order.items)
            {
                std::unique_ptr<sql::PreparedStatement> insert(
                    connection.prepareStatement(
                        "INSERT INTO purchase_order_items "
                        "(purchase_order_id, product_id, requested_quantity) "
                        "VALUES (?, ?, ?)"));
                insert->setInt(1, orderId);
                insert->setInt(2, item.productId);
                insert->setInt(3, item.requestedQuantity);
                insert->executeUpdate();
            }
            insertHistory(connection, orderId, PurchaseOrderStatus::Pending,
                          order.createdBy, "");
            connection.commit();
            connection.setAutoCommit(true);
            return readOrder(connection, orderId, true);
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

std::vector<PurchaseOrder> PurchaseOrderRepository::getAll()
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        std::unique_ptr<sql::Statement> statement(connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery(
            "SELECT po.purchase_order_id, po.supplier_id, s.supplier_name, "
            "po.status, po.created_by, u.full_name, "
            "DATE_FORMAT(po.created_at, '%Y-%m-%d %H:%i:%s'), "
            "DATE_FORMAT(po.updated_at, '%Y-%m-%d %H:%i:%s'), "
            "COALESCE(po.notes, ''), i.product_id, p.sku, p.product_name, "
            "i.requested_quantity "
            "FROM (SELECT purchase_order_id FROM purchase_orders "
            "ORDER BY created_at DESC, purchase_order_id DESC LIMIT 200) recent "
            "JOIN purchase_orders po "
            "ON po.purchase_order_id = recent.purchase_order_id "
            "JOIN suppliers s ON s.supplier_id = po.supplier_id "
            "JOIN users u ON u.user_id = po.created_by "
            "LEFT JOIN purchase_order_items i "
            "ON i.purchase_order_id = po.purchase_order_id "
            "LEFT JOIN products p ON p.product_id = i.product_id "
            "ORDER BY po.created_at DESC, po.purchase_order_id DESC, "
            "i.purchase_order_item_id"));
        std::vector<PurchaseOrder> orders;
        std::map<int, size_t> orderIndices;
        while (result->next())
        {
            const int id = result->getInt(1);
            auto [entry, inserted] =
                orderIndices.emplace(id, orders.size());
            if (inserted)
            {
                PurchaseOrder order;
                order.id = id;
                order.supplierId = result->getInt(2);
                order.supplierName = str(result->getString(3));
                order.status = readStatus(str(result->getString(4)));
                order.createdBy = result->getInt(5);
                order.createdByName = str(result->getString(6));
                order.createdAt = str(result->getString(7));
                order.updatedAt = str(result->getString(8));
                order.notes = str(result->getString(9));
                orders.push_back(std::move(order));
            }
            if (result->getInt(10) != 0)
            {
                PurchaseOrderItem item;
                item.productId = result->getInt(10);
                item.sku = str(result->getString(11));
                item.productName = str(result->getString(12));
                item.requestedQuantity = result->getInt(13);
                orders[entry->second].items.push_back(std::move(item));
            }
        }
        return orders;
    });
}

std::optional<PurchaseOrder> PurchaseOrderRepository::getById(int id)
{
    return guarded([&]() -> std::optional<PurchaseOrder>
    {
        try
        {
            return readOrder(m_db.get(), id, true);
        }
        catch (const NotFoundError&)
        {
            return std::nullopt;
        }
    });
}

PurchaseOrder PurchaseOrderRepository::approve(int id, int userId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);
        try
        {
            PurchaseOrder result = transition(
                connection, id, userId, PurchaseOrderStatus::Pending,
                PurchaseOrderStatus::Approved, "");
            connection.commit();
            connection.setAutoCommit(true);
            return result;
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

PurchaseOrder PurchaseOrderRepository::receive(
    int id, int userId,
    const std::map<int, StockBatchDetails>& batches)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);
        try
        {
            {
                std::unique_ptr<sql::PreparedStatement> lock(
                    connection.prepareStatement(
                        "SELECT status FROM purchase_orders "
                        "WHERE purchase_order_id = ? FOR UPDATE"));
                lock->setInt(1, id);
                std::unique_ptr<sql::ResultSet> result(lock->executeQuery());
                if (!result->next())
                    throw NotFoundError("Purchase order not found.");
                if (readStatus(str(result->getString(1))) !=
                    PurchaseOrderStatus::Approved)
                    throw ConstraintViolation(
                        "Only approved purchase orders can be received.");
            }

            struct ReceivedItem
            {
                int productId;
                int quantity;
            };
            std::vector<ReceivedItem> items;
            {
                std::unique_ptr<sql::PreparedStatement> query(
                    connection.prepareStatement(
                        "SELECT product_id, requested_quantity "
                        "FROM purchase_order_items "
                        "WHERE purchase_order_id = ? "
                        // A plain read here would fix the transaction's
                        // snapshot before the product rows are locked.
                        "ORDER BY product_id FOR UPDATE"));
                query->setInt(1, id);
                std::unique_ptr<sql::ResultSet> result(query->executeQuery());
                while (result->next())
                    items.push_back(
                        {result->getInt(1), result->getInt(2)});
            }
            for (const auto& entry : batches)
            {
                const int productId = entry.first;
                if (std::none_of(
                        items.begin(), items.end(),
                        [productId](const ReceivedItem& item)
                        {
                            return item.productId == productId;
                        }))
                    throw ConstraintViolation(
                        "A batch product is not on this purchase order.");
            }

            for (const ReceivedItem& item : items)
            {
                int current = 0;
                {
                    std::unique_ptr<sql::PreparedStatement> lock(
                        connection.prepareStatement(
                            "SELECT quantity FROM products "
                            "WHERE product_id = ? AND is_active = TRUE FOR UPDATE"));
                    lock->setInt(1, item.productId);
                    std::unique_ptr<sql::ResultSet> result(lock->executeQuery());
                    if (!result->next())
                        throw ConstraintViolation(
                            "A product on this order is missing or inactive.");
                    current = result->getInt(1);
                }
                const long long updated =
                    static_cast<long long>(current) + item.quantity;
                if (updated > std::numeric_limits<int>::max())
                    throw ConstraintViolation(
                        "Receiving this order would exceed the stock limit.");
                {
                    std::unique_ptr<sql::PreparedStatement> update(
                        connection.prepareStatement(
                            "UPDATE products SET quantity = ? "
                            "WHERE product_id = ?"));
                    update->setInt(1, static_cast<int>(updated));
                    update->setInt(2, item.productId);
                    update->executeUpdate();
                }
                {
                    std::unique_ptr<sql::PreparedStatement> movement(
                        connection.prepareStatement(
                            "INSERT INTO stock_movements "
                            "(product_id, movement_type, quantity_change, "
                            "reference_no, notes) "
                            "VALUES (?, 'IN', ?, ?, 'Purchase order received')"));
                    movement->setInt(1, item.productId);
                    movement->setInt(2, item.quantity);
                    movement->setString(3, "PO-" + std::to_string(id));
                    movement->executeUpdate();
                }
                const auto batch = batches.find(item.productId);
                if (batch != batches.end())
                {
                    long long movementId = 0;
                    {
                        std::unique_ptr<sql::Statement> idStatement(
                            connection.createStatement());
                        std::unique_ptr<sql::ResultSet> idResult(
                            idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
                        if (!idResult->next())
                            throw DatabaseError(
                                "Could not read the purchase receipt movement id.");
                        movementId = idResult->getInt64(1);
                    }
                    const long long batchId = insertStockBatch(
                        connection, item.productId, item.quantity, batch->second);
                    linkMovementToBatch(
                        connection, movementId, batchId, item.quantity);
                }
            }

            PurchaseOrder result = transition(
                connection, id, userId, PurchaseOrderStatus::Approved,
                PurchaseOrderStatus::Received, "");
            connection.commit();
            connection.setAutoCommit(true);
            return result;
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

PurchaseOrder PurchaseOrderRepository::cancel(
    int id, int userId, const std::string& note)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);
        try
        {
            PurchaseOrderStatus current;
            {
                std::unique_ptr<sql::PreparedStatement> lock(
                    connection.prepareStatement(
                        "SELECT status FROM purchase_orders "
                        "WHERE purchase_order_id = ? FOR UPDATE"));
                lock->setInt(1, id);
                std::unique_ptr<sql::ResultSet> result(lock->executeQuery());
                if (!result->next())
                    throw NotFoundError("Purchase order not found.");
                current = readStatus(str(result->getString(1)));
            }
            if (current != PurchaseOrderStatus::Pending &&
                current != PurchaseOrderStatus::Approved)
                throw ConstraintViolation(
                    "Only pending or approved purchase orders can be cancelled.");
            PurchaseOrder result = transition(
                connection, id, userId, current,
                PurchaseOrderStatus::Cancelled, note);
            connection.commit();
            connection.setAutoCommit(true);
            return result;
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}
