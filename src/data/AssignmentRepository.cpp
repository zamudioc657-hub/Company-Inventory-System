#include "data/AssignmentRepository.h"

#include <mariadb/conncpp.hpp>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <variant>

#include "data/BatchRepositoryHelpers.h"
#include "data/ConcurrencyErrors.h"
#include "data/DatabaseConnection.h"
#include "data/RepositoryErrors.h"

namespace
{
    constexpr int kDefaultLimit = 500;
    constexpr int kRecordLimit = 200;

    [[noreturn]] void translate(sql::SQLException& error)
    {
        throwIfConcurrencyConflict(error.getErrorCode());
        switch (error.getErrorCode())
        {
            case 1451:
            case 1452:
                throw ConstraintViolation(
                    "The product or user for this assignment does not exist.");
            case 4025:
            case 3819:
                throw ConstraintViolation(
                    "The assignment violates a database constraint.");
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

    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }

    // Nullable text column.
    std::string text(sql::ResultSet& result, int column)
    {
        const sql::SQLString value = result.getString(column);
        return result.wasNull() ? std::string() : std::string(value.c_str());
    }

    std::optional<int> optionalInt(sql::ResultSet& result, int column)
    {
        const int value = result.getInt(column);
        if (result.wasNull())
            return std::nullopt;
        return value;
    }

    std::optional<long long> optionalInt64(sql::ResultSet& result, int column)
    {
        const std::int64_t value = result.getInt64(column);
        if (result.wasNull())
            return std::nullopt;
        return static_cast<long long>(value);
    }

    void applyBatchCountAdjustment(sql::Connection& connection, int productId,
                                   int currentQuantity, int actualQuantity,
                                   long long movementId)
    {
        if (actualQuantity >= currentQuantity)
            return;

        std::vector<StockBatchBalance> batches;
        long long trackedQuantity = 0;
        std::unique_ptr<sql::PreparedStatement> batchQuery(
            connection.prepareStatement(
                "SELECT batch_id, remaining_quantity "
                "FROM stock_batches WHERE product_id = ? "
                "AND remaining_quantity > 0 "
                "ORDER BY expiration_date IS NULL, expiration_date, "
                "batch_id FOR UPDATE"));
        batchQuery->setInt(1, productId);
        std::unique_ptr<sql::ResultSet> batchResult(batchQuery->executeQuery());
        while (batchResult->next())
        {
            StockBatchBalance batch{
                batchResult->getInt64(1), batchResult->getInt(2), false};
            trackedQuantity += batch.remaining;
            batches.push_back(batch);
        }
        if (trackedQuantity > currentQuantity)
            throw ConstraintViolation(
                "Tracked batch quantities exceed the product stock.");

        const StockBatchAllocationPlan plan = planStockBatchAllocation(
            batches, currentQuantity - actualQuantity,
            static_cast<int>(currentQuantity - trackedQuantity), true, false);
        if (!plan.complete)
            throw ConstraintViolation(
                "Stock count adjustment exceeds the current stock quantity.");

        for (const StockBatchAllocation& allocation : plan.batches)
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
                    "A stock batch changed during count adjustment.");
            linkMovementToBatch(
                connection, movementId, allocation.batchId,
                allocation.quantity);
        }
    }

    // Values for the placeholders of a dynamically assembled statement, in
    // the order the placeholders appear. SQL text is built only from string
    // constants in this file; every caller-supplied value is bound here.
    class Params
    {
    public:
        void add(int value) { m_values.emplace_back(value); }
        void add(long long value) { m_values.emplace_back(value); }
        void add(const std::string& value) { m_values.emplace_back(value); }

        int bind(sql::PreparedStatement& statement, int index = 1) const
        {
            for (const auto& value : m_values)
            {
                if (const int* number = std::get_if<int>(&value))
                    statement.setInt(index, *number);
                else if (const long long* big = std::get_if<long long>(&value))
                    statement.setInt64(index, *big);
                else
                    statement.setString(index, std::get<std::string>(value));
                ++index;
            }
            return index;
        }

    private:
        std::vector<std::variant<int, long long, std::string>> m_values;
    };

    std::string where(const std::vector<std::string>& conditions)
    {
        std::string out;
        for (const std::string& condition : conditions)
            out += (out.empty() ? " WHERE " : " AND ") + condition;
        return out;
    }

    // Inclusive date range on a DATETIME column.
    void addDateRange(std::vector<std::string>& conditions, Params& params,
                      const std::string& column, const std::string& from,
                      const std::string& to)
    {
        if (!from.empty())
        {
            conditions.push_back(column + " >= ?");
            params.add(from);
        }
        if (!to.empty())
        {
            conditions.push_back(column + " < ? + INTERVAL 1 DAY");
            params.add(to);
        }
    }

    // ---- assignments ----------------------------------------------------

    constexpr const char* kSelectAssignment =
        "SELECT a.assignment_id, a.product_id, p.sku, p.product_name, "
        "c.category_name, s.supplier_name, p.quantity, p.reorder_level, "
        "p.unit, a.assigned_to, tu.full_name, a.assigned_by, bu.full_name, "
        "a.assignment_type, a.assignment_status, a.expected_quantity, "
        "a.actual_quantity, a.variance, a.movement_id, "
        "DATE_FORMAT(a.assigned_at, '%Y-%m-%d %H:%i:%s'), "
        "DATE_FORMAT(a.due_date, '%Y-%m-%d'), "
        "DATE_FORMAT(a.completed_at, '%Y-%m-%d %H:%i:%s'), "
        "a.notes, a.completion_notes, a.stock_count_ref, "
        "a.approval_status, a.approved_by, au.full_name, "
        "DATE_FORMAT(a.approved_at, '%Y-%m-%d %H:%i:%s'), "
        "a.approval_notes, sm.reference_no, sm.quantity_change, "
        "DATE_FORMAT(sm.created_at, '%Y-%m-%d %H:%i:%s'), sm.notes "
        "FROM record_assignments a "
        "JOIN products p ON p.product_id = a.product_id "
        "LEFT JOIN categories c ON c.category_id = p.category_id "
        "LEFT JOIN suppliers s ON s.supplier_id = p.supplier_id "
        "JOIN users tu ON tu.user_id = a.assigned_to "
        "JOIN users bu ON bu.user_id = a.assigned_by "
        "LEFT JOIN users au ON au.user_id = a.approved_by "
        "LEFT JOIN stock_movements sm ON sm.movement_id = a.movement_id";

    Assignment readAssignment(sql::ResultSet& rs)
    {
        Assignment a;
        a.id = rs.getInt64(1);
        a.productId = rs.getInt(2);
        a.sku = str(rs.getString(3));
        a.productName = str(rs.getString(4));
        a.categoryName = text(rs, 5);
        a.supplierName = text(rs, 6);
        a.currentQuantity = rs.getInt(7);
        a.reorderLevel = rs.getInt(8);
        a.unit = str(rs.getString(9));
        a.assignedTo = rs.getInt(10);
        a.assignedToName = str(rs.getString(11));
        a.assignedBy = rs.getInt(12);
        a.assignedByName = str(rs.getString(13));
        a.type = str(rs.getString(14));
        a.status = str(rs.getString(15));
        a.expectedQuantity = optionalInt(rs, 16);
        a.actualQuantity = optionalInt(rs, 17);
        a.variance = optionalInt(rs, 18);
        a.movementId = optionalInt64(rs, 19);
        a.assignedAt = text(rs, 20);
        a.dueDate = text(rs, 21);
        a.completedAt = text(rs, 22);
        a.notes = text(rs, 23);
        a.completionNotes = text(rs, 24);
        a.countReference = text(rs, 25);
        a.approvalStatus = str(rs.getString(26));
        a.approvedBy = optionalInt(rs, 27);
        a.approvedByName = text(rs, 28);
        a.approvedAt = text(rs, 29);
        a.approvalNotes = text(rs, 30);
        a.movementReference = text(rs, 31);
        a.movementQuantityChange = optionalInt(rs, 32);
        a.movementAt = text(rs, 33);
        a.movementNotes = text(rs, 34);
        return a;
    }

    void addStatusCondition(std::vector<std::string>& conditions,
                            Params& params, const std::string& status)
    {
        if (status.empty())
            return;
        if (status == "OPEN")
        {
            conditions.push_back(
                "a.assignment_status IN ('PENDING', 'IN_PROGRESS')");
            return;
        }
        conditions.push_back("a.assignment_status = ?");
        params.add(status);
    }

    // Open work is ordered by urgency; everything else newest first.
    std::string orderFor(const std::string& status)
    {
        if (status == "OPEN")
            return " ORDER BY (a.due_date IS NULL), a.due_date, "
                   "a.assigned_at, a.assignment_id";
        if (status == "COMPLETED")
            return " ORDER BY a.completed_at DESC, a.assignment_id DESC";
        return " ORDER BY a.assigned_at DESC, a.assignment_id DESC";
    }

    std::vector<Assignment> selectAssignments(
        sql::Connection& connection,
        const std::vector<std::string>& conditions, const Params& params,
        const std::string& orderBy, int limit)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                std::string(kSelectAssignment) + where(conditions) + orderBy +
                " LIMIT ?"));
        const int next = params.bind(*statement);
        statement->setInt(next, limit > 0 ? limit : kDefaultLimit);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<Assignment> assignments;
        while (result->next())
            assignments.push_back(readAssignment(*result));
        return assignments;
    }

    std::optional<Assignment> selectOne(sql::Connection& connection,
                                        long long assignmentId,
                                        std::optional<int> userId)
    {
        std::vector<std::string> conditions{"a.assignment_id = ?"};
        Params params;
        params.add(assignmentId);
        if (userId)
        {
            conditions.push_back("a.assigned_to = ?");
            params.add(*userId);
        }
        auto found = selectAssignments(connection, conditions, params, "", 1);
        if (found.empty())
            return std::nullopt;
        return std::move(found.front());
    }

    void rollbackAndRestore(sql::Connection& connection,
                            std::exception_ptr failure)
    {
        try
        {
            connection.rollback();
        }
        catch (const sql::SQLException& error)
        {
            throw DatabaseError(
                std::string("Assignment transaction rollback failed: ") +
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

    long long lastInsertId(sql::Connection& connection)
    {
        std::unique_ptr<sql::Statement> statement(connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(
            statement->executeQuery("SELECT LAST_INSERT_ID()"));
        if (!result->next())
            throw DatabaseError("Could not read the new row id.");
        return result->getInt64(1);
    }

    // ---- staff records --------------------------------------------------

    constexpr const char* kSelectRecord =
        "SELECT p.product_id, p.sku, p.product_name, p.description, "
        "c.category_name, s.supplier_name, p.quantity, p.reorder_level, "
        "p.unit, p.is_active, "
        "(SELECT COUNT(*) FROM record_assignments x "
        " WHERE x.product_id = p.product_id AND x.assigned_to = ?), "
        "(SELECT DATE_FORMAT(MAX(x.assigned_at), '%Y-%m-%d %H:%i:%s') "
        " FROM record_assignments x "
        " WHERE x.product_id = p.product_id AND x.assigned_to = ?) "
        "FROM products p "
        "LEFT JOIN categories c ON c.category_id = p.category_id "
        "LEFT JOIN suppliers s ON s.supplier_id = p.supplier_id";

    StaffRecord readRecord(sql::ResultSet& rs)
    {
        StaffRecord record;
        record.productId = rs.getInt(1);
        record.sku = str(rs.getString(2));
        record.productName = str(rs.getString(3));
        record.description = text(rs, 4);
        record.categoryName = text(rs, 5);
        record.supplierName = text(rs, 6);
        record.quantity = rs.getInt(7);
        record.reorderLevel = rs.getInt(8);
        record.unit = str(rs.getString(9));
        record.active = rs.getBoolean(10);
        record.assignmentCount = rs.getInt(11);
        record.lastAssignedAt = text(rs, 12);
        return record;
    }

    // ---- staff reports --------------------------------------------------

    struct ReportQuery
    {
        std::vector<ReportColumn> columns;
        std::string select;
        std::string from;
        std::vector<std::string> conditions;
        std::string groupBy;
        std::string orderBy;
        Params params;  // for the conditions, in order
    };

    ReportQuery buildReport(int userId, StaffReportType type,
                            const ReportFilter& filter)
    {
        ReportQuery query;
        // The user id comes from the session and is always the first
        // condition of every staff report.
        const auto ownOnly = [&]
        {
            query.conditions.push_back("a.assigned_to = ?");
            query.params.add(userId);
        };

        switch (type)
        {
            case StaffReportType::AssignedSummary:
                query.columns = {{"Status"}, {"Assignments", true},
                                 {"Stock counts", true}, {"Reviews", true},
                                 {"Overdue", true}, {"Oldest assigned"}};
                query.select =
                    "REPLACE(a.assignment_status, '_', ' '), COUNT(*), "
                    "CAST(SUM(a.assignment_type = 'STOCK_COUNT') AS SIGNED), "
                    "CAST(SUM(a.assignment_type = 'REVIEW') AS SIGNED), "
                    "CAST(SUM(a.assignment_status IN ('PENDING', "
                    "'IN_PROGRESS') AND a.due_date < CURDATE()) AS SIGNED), "
                    "DATE_FORMAT(MIN(a.assigned_at), '%Y-%m-%d')";
                query.from = " FROM record_assignments a";
                ownOnly();
                addDateRange(query.conditions, query.params, "a.assigned_at",
                             filter.dateFrom, filter.dateTo);
                query.groupBy = " GROUP BY a.assignment_status";
                query.orderBy =
                    "FIELD(a.assignment_status, 'PENDING', 'IN_PROGRESS', "
                    "'COMPLETED', 'CANCELLED')";
                break;

            case StaffReportType::CompletedSummary:
                query.columns = {{"Completed"}, {"Assignment", true},
                                 {"Count reference"}, {"SKU"}, {"Product"}, {"Type"},
                                 {"Expected", true}, {"Counted", true},
                                 {"Variance", true}, {"Approval"},
                                 {"Approved by"}, {"Adjustment reference"},
                                 {"Adjustment", true}, {"Notes"}};
                query.select =
                    "DATE_FORMAT(a.completed_at, '%Y-%m-%d %H:%i:%s'), "
                    "a.assignment_id, a.stock_count_ref, p.sku, p.product_name, "
                    "REPLACE(a.assignment_type, '_', ' '), "
                    "a.expected_quantity, a.actual_quantity, a.variance, "
                    "a.approval_status, au.full_name, sm.reference_no, "
                    "CAST(sm.quantity_change AS SIGNED), a.completion_notes";
                query.from =
                    " FROM record_assignments a "
                    "JOIN products p ON p.product_id = a.product_id "
                    "LEFT JOIN users au ON au.user_id = a.approved_by "
                    "LEFT JOIN stock_movements sm ON sm.movement_id = a.movement_id";
                ownOnly();
                query.conditions.push_back(
                    "a.assignment_status = 'COMPLETED'");
                addDateRange(query.conditions, query.params, "a.completed_at",
                             filter.dateFrom, filter.dateTo);
                query.orderBy = "a.completed_at DESC, a.assignment_id DESC";
                break;

            case StaffReportType::Transactions:
                query.columns = {{"Date"}, {"Assignment", true}, {"SKU"},
                                 {"Product"}, {"Type"},
                                 {"Stock change", true}, {"Reference"},
                                 {"Notes"}};
                query.select =
                    "DATE_FORMAT(m.created_at, '%Y-%m-%d %H:%i:%s'), "
                    "a.assignment_id, p.sku, p.product_name, "
                    "m.movement_type, CAST(m.quantity_change AS SIGNED), "
                    "m.reference_no, m.notes";
                // Only movements posted by the user's own assignments.
                query.from =
                    " FROM stock_movements m "
                    "JOIN record_assignments a "
                    "ON a.movement_id = m.movement_id "
                    "JOIN products p ON p.product_id = m.product_id";
                ownOnly();
                addDateRange(query.conditions, query.params, "m.created_at",
                             filter.dateFrom, filter.dateTo);
                query.orderBy = "m.created_at DESC, m.movement_id DESC";
                break;

            case StaffReportType::Inventory:
                query.columns = {{"SKU"}, {"Product"}, {"Category"},
                                 {"Quantity", true}, {"Unit"},
                                 {"Reorder level", true}, {"Stock status"},
                                 {"Open assignments", true}};
                // userId is an integer taken from the session, never from
                // the request, so it is safe to write into the text.
                query.select =
                    "p.sku, p.product_name, c.category_name, p.quantity, "
                    "p.unit, p.reorder_level, "
                    "IF(p.quantity = 0, 'Out of stock', "
                    "IF(p.quantity <= p.reorder_level, 'Low stock', 'OK')), "
                    "(SELECT COUNT(*) FROM record_assignments o "
                    "WHERE o.product_id = p.product_id AND o.assigned_to = " +
                    std::to_string(userId) +
                    " AND o.assignment_status IN ('PENDING', 'IN_PROGRESS'))";
                query.from =
                    " FROM products p "
                    "LEFT JOIN categories c ON c.category_id = p.category_id";
                query.conditions.push_back(
                    "EXISTS (SELECT 1 FROM record_assignments a "
                    "WHERE a.product_id = p.product_id AND a.assigned_to = ?)");
                query.params.add(userId);
                query.orderBy = "p.product_name, p.product_id";
                break;
        }
        return query;
    }
}

AssignmentRepository::AssignmentRepository(DatabaseConnection& db) : m_db(db) {}

Assignment AssignmentRepository::create(const NewAssignment& request)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();

        {
            std::unique_ptr<sql::PreparedStatement> assignee(
                connection.prepareStatement(
                    "SELECT 1 FROM users u "
                    "JOIN user_roles ur ON ur.user_id = u.user_id "
                    "JOIN roles r ON r.role_id = ur.role_id "
                    "WHERE u.user_id = ? AND u.is_active = TRUE "
                    "AND r.role_name = 'staff' LIMIT 1"));
            assignee->setInt(1, request.assignedTo);
            std::unique_ptr<sql::ResultSet> result(assignee->executeQuery());
            if (!result->next())
                throw ConstraintViolation(
                    "Work can only be assigned to an active Staff account.");
        }

        int currentQuantity = 0;
        {
            std::unique_ptr<sql::PreparedStatement> product(
                connection.prepareStatement(
                    "SELECT quantity, is_active FROM products "
                    "WHERE product_id = ?"));
            product->setInt(1, request.productId);
            std::unique_ptr<sql::ResultSet> result(product->executeQuery());
            if (!result->next())
                throw ConstraintViolation("Product not found.");
            currentQuantity = result->getInt(1);
            if (!result->getBoolean(2))
                throw ConstraintViolation(
                    "Cannot assign work for an inactive product.");
        }

        std::unique_ptr<sql::PreparedStatement> insert(
            connection.prepareStatement(
                "INSERT INTO record_assignments (product_id, assigned_to, "
                "assigned_by, assignment_type, expected_quantity, due_date, "
                "notes) VALUES (?, ?, ?, ?, ?, ?, ?)"));
        insert->setInt(1, request.productId);
        insert->setInt(2, request.assignedTo);
        insert->setInt(3, request.assignedBy);
        insert->setString(4, request.type);
        if (request.type == assignment::kStockCount)
            insert->setInt(5, request.expectedQuantity.value_or(currentQuantity));
        else
            insert->setNull(5, sql::Types::INTEGER);
        if (request.dueDate.empty())
            insert->setNull(6, sql::Types::DATE);
        else
            insert->setString(6, request.dueDate);
        if (request.notes.empty())
            insert->setNull(7, sql::Types::VARCHAR);
        else
            insert->setString(7, request.notes);
        insert->executeUpdate();

        const long long id = lastInsertId(connection);
        if (request.type == assignment::kStockCount)
        {
            std::unique_ptr<sql::PreparedStatement> reference(
                connection.prepareStatement(
                    "UPDATE record_assignments "
                    "SET stock_count_ref = CONCAT('SC-', assignment_id) "
                    "WHERE assignment_id = ?"));
            reference->setInt64(1, id);
            if (reference->executeUpdate() != 1)
                throw DatabaseError("Could not assign a stock count reference.");
        }
        auto created = selectOne(connection, id, std::nullopt);
        if (!created)
            throw DatabaseError("Could not read the new assignment.");
        return *created;
    });
}

std::vector<Assignment> AssignmentRepository::listAll(
    const AssignmentFilter& filter)
{
    return guarded([&]
    {
        std::vector<std::string> conditions;
        Params params;
        if (filter.assignedTo > 0)
        {
            conditions.push_back("a.assigned_to = ?");
            params.add(filter.assignedTo);
        }
        addStatusCondition(conditions, params, filter.status);
        if (!filter.approvalStatus.empty())
        {
            conditions.push_back("a.approval_status = ?");
            params.add(filter.approvalStatus);
        }
        return selectAssignments(m_db.get(), conditions, params,
                                 orderFor(filter.status), filter.limit);
    });
}

void AssignmentRepository::cancel(long long assignmentId)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE record_assignments SET "
                "assignment_status = 'CANCELLED' "
                "WHERE assignment_id = ? "
                "AND assignment_status IN ('PENDING', 'IN_PROGRESS')"));
        statement->setInt64(1, assignmentId);
        if (statement->executeUpdate() != 1)
            throw ConstraintViolation(
                "Only an existing open assignment can be cancelled.");
    });
}

Assignment AssignmentRepository::reviewCount(long long assignmentId,
                                             int adminId, bool approve,
                                             const std::string& notes)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);

        try
        {
            int productId = 0;
            int actualQuantity = 0;
            std::optional<int> expected;
            std::string countReference;
            std::string completionNotes;
            {
                std::unique_ptr<sql::PreparedStatement> lockAssignment(
                    connection.prepareStatement(
                        "SELECT assignment_type, assignment_status, "
                        "approval_status, product_id, actual_quantity, "
                        "expected_quantity, stock_count_ref, completion_notes "
                        "FROM record_assignments WHERE assignment_id = ? "
                        "FOR UPDATE"));
                lockAssignment->setInt64(1, assignmentId);
                std::unique_ptr<sql::ResultSet> row(
                    lockAssignment->executeQuery());
                if (!row->next())
                    throw ConstraintViolation("Assignment not found.");
                if (str(row->getString(1)) != assignment::kStockCount ||
                    str(row->getString(2)) != assignment::kCompleted ||
                    str(row->getString(3)) != assignment::kApprovalPending)
                    throw ConstraintViolation(
                        "Only a completed stock count awaiting approval can be reviewed.");
                productId = row->getInt(4);
                actualQuantity = row->getInt(5);
                expected = optionalInt(*row, 6);
                countReference = text(*row, 7);
                completionNotes = text(*row, 8);
            }

            std::optional<long long> movementId;
            if (approve)
            {
                int currentQuantity = 0;
                bool productActive = false;
                {
                    std::unique_ptr<sql::PreparedStatement> lockProduct(
                        connection.prepareStatement(
                            "SELECT quantity, is_active FROM products "
                            "WHERE product_id = ? FOR UPDATE"));
                    lockProduct->setInt(1, productId);
                    std::unique_ptr<sql::ResultSet> product(
                        lockProduct->executeQuery());
                    if (!product->next())
                        throw ConstraintViolation("Product not found.");
                    currentQuantity = product->getInt(1);
                    productActive = product->getBoolean(2);
                }
                if (!productActive)
                    throw ConstraintViolation(
                        "Cannot approve a count for an inactive product.");

                // Approval sets stock to the counted figure, which would
                // erase anything received or released since the count.
                // Timestamps have whole seconds, so >= errs on the safe side.
                {
                    std::unique_ptr<sql::PreparedStatement> later(
                        connection.prepareStatement(
                            "SELECT 1 FROM stock_movements m "
                            "JOIN record_assignments a "
                            "ON a.assignment_id = ? "
                            "WHERE m.product_id = a.product_id "
                            "AND m.created_at >= a.completed_at LIMIT 1"));
                    later->setInt64(1, assignmentId);
                    std::unique_ptr<sql::ResultSet> moved(
                        later->executeQuery());
                    if (moved->next())
                        throw ConstraintViolation(
                            "Stock for this product has moved since it was "
                            "counted, so approving would overwrite those "
                            "movements. Reject this count and assign a new "
                            "one.");
                }

                const int adjustment = actualQuantity - currentQuantity;
                if (adjustment != 0)
                {
                    std::unique_ptr<sql::PreparedStatement> updateProduct(
                        connection.prepareStatement(
                            "UPDATE products SET quantity = ? "
                            "WHERE product_id = ?"));
                    updateProduct->setInt(1, actualQuantity);
                    updateProduct->setInt(2, productId);
                    if (updateProduct->executeUpdate() != 1)
                        throw ConstraintViolation("Product not found.");

                    std::string movementNotes =
                        "Approved stock count " + countReference +
                        ": counted " + std::to_string(actualQuantity) +
                        ", system " + std::to_string(currentQuantity);
                    if (expected)
                        movementNotes +=
                            ", expected " + std::to_string(*expected);
                    if (!completionNotes.empty())
                        movementNotes += ". " + completionNotes;
                    if (!notes.empty())
                        movementNotes += ". Admin review: " + notes;
                    if (movementNotes.size() > 500)
                        movementNotes.resize(500);

                    std::unique_ptr<sql::PreparedStatement> insertMovement(
                        connection.prepareStatement(
                            "INSERT INTO stock_movements (product_id, "
                            "movement_type, quantity_change, reference_no, "
                            "notes) VALUES (?, 'ADJUSTMENT', ?, ?, ?)"));
                    insertMovement->setInt(1, productId);
                    insertMovement->setInt(2, adjustment);
                    insertMovement->setString(3, countReference);
                    insertMovement->setString(4, movementNotes);
                    insertMovement->executeUpdate();
                    movementId = lastInsertId(connection);
                    applyBatchCountAdjustment(
                        connection, productId, currentQuantity,
                        actualQuantity, *movementId);
                }
            }

            std::unique_ptr<sql::PreparedStatement> review(
                connection.prepareStatement(
                    "UPDATE record_assignments SET approval_status = ?, "
                    "approved_by = ?, approved_at = NOW(), approval_notes = ?, "
                    "movement_id = COALESCE(?, movement_id) "
                    "WHERE assignment_id = ? "
                    "AND approval_status = 'PENDING'"));
            review->setString(
                1, approve ? assignment::kApprovalApproved
                           : assignment::kApprovalRejected);
            review->setInt(2, adminId);
            if (notes.empty())
                review->setNull(3, sql::Types::VARCHAR);
            else
                review->setString(3, notes);
            if (movementId)
                review->setInt64(4, *movementId);
            else
                review->setNull(4, sql::Types::BIGINT);
            review->setInt64(5, assignmentId);
            if (review->executeUpdate() != 1)
                throw ConstraintViolation(
                    "This stock count has already been reviewed.");

            connection.commit();
            connection.setAutoCommit(true);

            const auto reviewed = selectOne(connection, assignmentId,
                                            std::nullopt);
            if (!reviewed)
                throw DatabaseError("Could not read the reviewed assignment.");
            return *reviewed;
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

std::vector<Assignment> AssignmentRepository::listForUser(
    int userId, const AssignmentFilter& filter)
{
    return guarded([&]
    {
        std::vector<std::string> conditions{"a.assigned_to = ?"};
        Params params;
        params.add(userId);
        addStatusCondition(conditions, params, filter.status);
        return selectAssignments(m_db.get(), conditions, params,
                                 orderFor(filter.status), filter.limit);
    });
}

std::optional<Assignment> AssignmentRepository::findForUser(
    long long assignmentId, int userId)
{
    return guarded([&]
    { return selectOne(m_db.get(), assignmentId, userId); });
}

void AssignmentRepository::start(long long assignmentId, int userId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "UPDATE record_assignments SET "
                "assignment_status = 'IN_PROGRESS', started_at = NOW() "
                "WHERE assignment_id = ? AND assigned_to = ? "
                "AND assignment_status = 'PENDING'"));
        statement->setInt64(1, assignmentId);
        statement->setInt(2, userId);
        if (statement->executeUpdate() == 1)
            return;

        // Nothing changed: report why, without revealing other users' work.
        const auto existing = selectOne(connection, assignmentId, userId);
        if (!existing)
            throw ConstraintViolation("Assignment not found.");
        if (existing->status != assignment::kInProgress)
            throw ConstraintViolation(
                "Only a pending assignment can be started.");
    });
}

CompletionResult AssignmentRepository::complete(
    long long assignmentId, int userId,
    const std::optional<int>& actualQuantity,
    const std::string& completionNotes,
    const std::optional<int>& expectedSystemQuantity)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);

        try
        {
            CompletionResult outcome;

            std::string type;
            std::string status;
            int productId = 0;
            std::optional<int> expected;
            std::string countReference;
            {
                // The ownership test is part of the locking query: a user
                // who guesses another user's assignment id finds nothing.
                std::unique_ptr<sql::PreparedStatement> lockAssignment(
                    connection.prepareStatement(
                        "SELECT assignment_type, assignment_status, "
                        "product_id, expected_quantity, stock_count_ref "
                        "FROM record_assignments "
                        "WHERE assignment_id = ? AND assigned_to = ? "
                        "FOR UPDATE"));
                lockAssignment->setInt64(1, assignmentId);
                lockAssignment->setInt(2, userId);
                std::unique_ptr<sql::ResultSet> row(
                    lockAssignment->executeQuery());
                if (!row->next())
                    throw ConstraintViolation("Assignment not found.");
                type = str(row->getString(1));
                status = str(row->getString(2));
                productId = row->getInt(3);
                expected = optionalInt(*row, 4);
                countReference = text(*row, 5);
            }

            if (status != assignment::kPending &&
                status != assignment::kInProgress)
                throw ConstraintViolation(
                    "This assignment is already " +
                    std::string(status == assignment::kCompleted
                                    ? "completed." : "cancelled."));

            std::optional<int> variance;
            std::optional<long long> movementId;

            if (type == assignment::kStockCount)
            {
                if (!actualQuantity)
                    throw ConstraintViolation(
                        "The counted quantity is required for a stock count.");

                int systemQuantity = 0;
                bool productActive = false;
                {
                    std::unique_ptr<sql::PreparedStatement> lockProduct(
                        connection.prepareStatement(
                            "SELECT quantity, is_active FROM products "
                            "WHERE product_id = ? FOR UPDATE"));
                    lockProduct->setInt(1, productId);
                    std::unique_ptr<sql::ResultSet> product(
                        lockProduct->executeQuery());
                    if (!product->next())
                        throw ConstraintViolation("Product not found.");
                    systemQuantity = product->getInt(1);
                    productActive = product->getBoolean(2);
                }
                if (!productActive)
                    throw ConstraintViolation(
                        "Cannot count an inactive product.");
                if (expectedSystemQuantity &&
                    *expectedSystemQuantity != systemQuantity)
                    throw ConstraintViolation(
                        "Stock changed from " +
                        std::to_string(*expectedSystemQuantity) + " to " +
                        std::to_string(systemQuantity) +
                        " while you were counting. Nothing was saved; count "
                        "again and resubmit.");

                const int comparisonQuantity = expected.value_or(systemQuantity);
                const long long difference =
                    static_cast<long long>(*actualQuantity) - comparisonQuantity;
                const long long magnitude =
                    difference < 0 ? -difference : difference;
                variance = static_cast<int>(difference);
                outcome.previousQuantity = systemQuantity;
                const bool requiresApproval =
                    magnitude * 100 >
                    static_cast<long long>(comparisonQuantity) * 10;
                outcome.newQuantity =
                    requiresApproval ? systemQuantity : *actualQuantity;
                const long long adjustment =
                    static_cast<long long>(*actualQuantity) - systemQuantity;

                if (!requiresApproval && adjustment != 0)
                {
                    std::unique_ptr<sql::PreparedStatement> updateProduct(
                        connection.prepareStatement(
                            "UPDATE products SET quantity = ? "
                            "WHERE product_id = ?"));
                    updateProduct->setInt(1, *actualQuantity);
                    updateProduct->setInt(2, productId);
                    if (updateProduct->executeUpdate() != 1)
                        throw ConstraintViolation("Product not found.");

                    std::string note =
                        "Stock count " + countReference + ": counted " +
                        std::to_string(*actualQuantity) + ", system " +
                        std::to_string(systemQuantity);
                    if (expected)
                        note += ", expected " + std::to_string(*expected);
                    if (!completionNotes.empty())
                        note += ". " + completionNotes;
                    if (note.size() > 500)
                        note.resize(500);

                    std::unique_ptr<sql::PreparedStatement> insertMovement(
                        connection.prepareStatement(
                            "INSERT INTO stock_movements (product_id, "
                            "movement_type, quantity_change, reference_no, "
                            "notes) VALUES (?, 'ADJUSTMENT', ?, ?, ?)"));
                    insertMovement->setInt(1, productId);
                    insertMovement->setInt(2, static_cast<int>(adjustment));
                    insertMovement->setString(3, countReference);
                    insertMovement->setString(4, note);
                    insertMovement->executeUpdate();
                    movementId = lastInsertId(connection);
                    applyBatchCountAdjustment(
                        connection, productId, systemQuantity,
                        *actualQuantity, *movementId);
                    outcome.adjusted = true;
                }
                if (requiresApproval)
                    outcome.assignment.approvalStatus =
                        assignment::kApprovalPending;
            }
            else if (actualQuantity)
            {
                throw ConstraintViolation(
                    "A review assignment does not take a counted quantity.");
            }

            {
                std::unique_ptr<sql::PreparedStatement> close(
                    connection.prepareStatement(
                        "UPDATE record_assignments SET "
                        "assignment_status = 'COMPLETED', "
                        "actual_quantity = ?, variance = ?, movement_id = ?, "
                        "approval_status = ?, completion_notes = ?, "
                        "completed_at = NOW() "
                        "WHERE assignment_id = ? AND assigned_to = ?"));
                if (actualQuantity)
                    close->setInt(1, *actualQuantity);
                else
                    close->setNull(1, sql::Types::INTEGER);
                if (variance)
                    close->setInt(2, *variance);
                else
                    close->setNull(2, sql::Types::INTEGER);
                if (movementId)
                    close->setInt64(3, *movementId);
                else
                    close->setNull(3, sql::Types::BIGINT);
                close->setString(
                    4, outcome.assignment.approvalStatus.empty()
                           ? assignment::kApprovalNotRequired
                           : outcome.assignment.approvalStatus);
                if (completionNotes.empty())
                    close->setNull(5, sql::Types::VARCHAR);
                else
                    close->setString(5, completionNotes);
                close->setInt64(6, assignmentId);
                close->setInt(7, userId);
                if (close->executeUpdate() != 1)
                    throw ConstraintViolation("Assignment not found.");
            }

            connection.commit();
            connection.setAutoCommit(true);

            auto closed = selectOne(connection, assignmentId, userId);
            if (!closed)
                throw DatabaseError("Could not read the completed assignment.");
            outcome.assignment = std::move(*closed);
            return outcome;
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

std::vector<StaffRecord> AssignmentRepository::searchRecords(
    int userId, const StaffRecordFilter& filter)
{
    return guarded([&]
    {
        // The EXISTS clause is what limits results to authorized records;
        // the status and date filters apply to the user's own assignments.
        std::string exists =
            "EXISTS (SELECT 1 FROM record_assignments a "
            "WHERE a.product_id = p.product_id AND a.assigned_to = ?";
        Params params;
        params.add(userId);  // select list: assignment count
        params.add(userId);  // select list: last assigned
        params.add(userId);  // EXISTS
        std::vector<std::string> assignmentConditions;
        Params assignmentParams;
        addStatusCondition(assignmentConditions, assignmentParams,
                           filter.status);
        addDateRange(assignmentConditions, assignmentParams, "a.assigned_at",
                     filter.dateFrom, filter.dateTo);
        for (const std::string& condition : assignmentConditions)
            exists += " AND " + condition;
        exists += ")";

        std::vector<std::string> conditions{exists};
        // Bound after the EXISTS placeholders, in the order they appear.
        Params tail = assignmentParams;
        if (!filter.productName.empty())
        {
            // INSTR rather than LIKE, so % and _ match literally.
            conditions.push_back("INSTR(p.product_name, ?) > 0");
            tail.add(filter.productName);
        }
        if (!filter.sku.empty())
        {
            conditions.push_back("INSTR(p.sku, ?) > 0");
            tail.add(filter.sku);
        }
        if (filter.categoryId > 0)
        {
            conditions.push_back("p.category_id = ?");
            tail.add(filter.categoryId);
        }

        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kSelectRecord) + where(conditions) +
                " ORDER BY p.product_name, p.product_id LIMIT ?"));
        int index = params.bind(*statement);
        index = tail.bind(*statement, index);
        statement->setInt(index, kRecordLimit);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<StaffRecord> records;
        while (result->next())
            records.push_back(readRecord(*result));
        return records;
    });
}

std::optional<StaffRecord> AssignmentRepository::getRecord(int userId,
                                                           int productId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                std::string(kSelectRecord) +
                " WHERE p.product_id = ? AND EXISTS ("
                "SELECT 1 FROM record_assignments a "
                "WHERE a.product_id = p.product_id AND a.assigned_to = ?)"));
        statement->setInt(1, userId);
        statement->setInt(2, userId);
        statement->setInt(3, productId);
        statement->setInt(4, userId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            return std::optional<StaffRecord>();
        StaffRecord record = readRecord(*result);

        Params params;
        params.add(userId);
        params.add(productId);
        record.assignments = selectAssignments(
            connection, {"a.assigned_to = ?", "a.product_id = ?"}, params,
            " ORDER BY a.assigned_at DESC, a.assignment_id DESC", 0);
        return std::optional<StaffRecord>(std::move(record));
    });
}

std::vector<ReportOption> AssignmentRepository::recordCategories(int userId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT DISTINCT c.category_id, c.category_name "
                "FROM record_assignments a "
                "JOIN products p ON p.product_id = a.product_id "
                "JOIN categories c ON c.category_id = p.category_id "
                "WHERE a.assigned_to = ? ORDER BY c.category_name"));
        statement->setInt(1, userId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        std::vector<ReportOption> options;
        while (result->next())
            options.push_back({result->getInt(1), str(result->getString(2))});
        return options;
    });
}

AssignmentCounts AssignmentRepository::counts(int userId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT COUNT(*), "
                "CAST(COALESCE(SUM(assignment_status = 'PENDING'), 0) AS SIGNED), "
                "CAST(COALESCE(SUM(assignment_status = 'IN_PROGRESS'), 0) AS SIGNED), "
                "CAST(COALESCE(SUM(assignment_status = 'COMPLETED'), 0) AS SIGNED), "
                "CAST(COALESCE(SUM(assignment_status IN ('PENDING', 'IN_PROGRESS') "
                "AND due_date < CURDATE()), 0) AS SIGNED) "
                "FROM record_assignments "
                "WHERE assigned_to = ? AND assignment_status <> 'CANCELLED'"));
        statement->setInt(1, userId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        AssignmentCounts counts;
        if (result->next())
        {
            counts.total = result->getInt(1);
            counts.pending = result->getInt(2);
            counts.inProgress = result->getInt(3);
            counts.completed = result->getInt(4);
            counts.overdue = result->getInt(5);
        }
        return counts;
    });
}

std::vector<StaffNotification> AssignmentRepository::notifications(int userId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT a.assignment_id, p.product_name, a.assignment_type, "
                "DATE_FORMAT(a.assigned_at, '%Y-%m-%d %H:%i:%s'), "
                "DATE_FORMAT(a.due_date, '%Y-%m-%d'), "
                "(a.due_date IS NOT NULL AND a.due_date < CURDATE()), "
                "(a.due_date IS NOT NULL AND a.due_date >= CURDATE() "
                " AND a.due_date <= CURDATE() + INTERVAL 2 DAY), "
                "(a.assigned_at >= NOW() - INTERVAL 3 DAY) "
                "FROM record_assignments a "
                "JOIN products p ON p.product_id = a.product_id "
                "WHERE a.assigned_to = ? "
                "AND a.assignment_status IN ('PENDING', 'IN_PROGRESS') "
                "ORDER BY (a.due_date IS NULL), a.due_date, a.assigned_at DESC "
                "LIMIT 50"));
        statement->setInt(1, userId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<StaffNotification> notes;
        while (result->next())
        {
            const long long id = result->getInt64(1);
            const std::string product = str(result->getString(2));
            const std::string kindOfWork =
                str(result->getString(3)) == assignment::kStockCount
                    ? "stock count" : "record review";
            const std::string assignedAt = text(*result, 4);
            const std::string due = text(*result, 5);
            const std::string subject = "Assignment #" + std::to_string(id) +
                                        " (" + kindOfWork + ": " + product + ")";
            if (result->getBoolean(6))
                notes.push_back({id, "overdue",
                                 subject + " was due on " + due + ".", due});
            else if (result->getBoolean(7))
                notes.push_back({id, "due_soon",
                                 subject + " is due on " + due + ".", due});
            else if (result->getBoolean(8))
                notes.push_back({id, "new",
                                 subject + " was assigned to you.",
                                 assignedAt});
        }
        return notes;
    });
}

ReportPage AssignmentRepository::report(int userId, StaffReportType type,
                                        const ReportFilter& filter, int page,
                                        int pageSize)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        const ReportQuery query = buildReport(userId, type, filter);

        ReportPage report;
        report.columns = query.columns;
        report.page = page;
        report.pageSize = pageSize;

        {
            std::unique_ptr<sql::PreparedStatement> count(
                connection.prepareStatement(
                    "SELECT COUNT(*) FROM (SELECT 1" + query.from +
                    where(query.conditions) + query.groupBy + ") counted"));
            query.params.bind(*count);
            std::unique_ptr<sql::ResultSet> result(count->executeQuery());
            if (result->next())
                report.totalRows = result->getInt64(1);
        }

        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT " + query.select + query.from +
                where(query.conditions) + query.groupBy + " ORDER BY " +
                query.orderBy + " LIMIT ? OFFSET ?"));
        int index = query.params.bind(*statement);
        statement->setInt(index++, pageSize);
        statement->setInt64(
            index, static_cast<std::int64_t>(page - 1) * pageSize);

        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        const int columnCount = static_cast<int>(query.columns.size());
        while (result->next())
        {
            std::vector<std::string> row;
            row.reserve(query.columns.size());
            for (int column = 1; column <= columnCount; ++column)
                row.push_back(text(*result, column));
            report.rows.push_back(std::move(row));
        }
        return report;
    });
}
