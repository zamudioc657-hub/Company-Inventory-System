#include "data/CustomerRepository.h"

#include <mariadb/conncpp.hpp>

#include <algorithm>
#include <exception>
#include <memory>
#include <string>
#include <type_traits>

#include "application/ServiceErrors.h"
#include "domain/Money.h"

namespace
{
    const char* kCustomerSelect =
        "SELECT c.customer_id, c.first_name, c.last_name, c.email, c.phone, "
        "c.verification_status, COALESCE(c.verification_method, ''), "
        "c.verification_reference, "
        "COALESCE(DATE_FORMAT(c.verified_at, '%Y-%m-%d %H:%i:%s'), ''), "
        "COALESCE(v.full_name, ''), c.membership_type, c.membership_status, "
        "COALESCE(DATE_FORMAT(c.membership_starts_at, '%Y-%m-%d'), ''), "
        "COALESCE(DATE_FORMAT(c.membership_ends_at, '%Y-%m-%d'), ''), "
        "DATE_FORMAT(c.created_at, '%Y-%m-%d %H:%i:%s'), creator.full_name "
        "FROM customers c "
        "JOIN users creator ON creator.user_id = c.created_by "
        "LEFT JOIN users v ON v.user_id = c.verified_by ";

    std::string text(sql::ResultSet& result, int column)
    {
        const sql::SQLString value = result.getString(column);
        return result.wasNull() ? std::string() : std::string(value.c_str());
    }

    std::int64_t cents(const std::string& value)
    {
        const auto money = Money::parse(value);
        if (!money)
            throw DatabaseError("Database contains an invalid monetary value.");
        return money->cents();
    }

    Customer readCustomer(sql::ResultSet& result)
    {
        Customer customer;
        customer.id = result.getInt(1);
        customer.firstName = text(result, 2);
        customer.lastName = text(result, 3);
        customer.email = text(result, 4);
        customer.phone = text(result, 5);
        customer.verificationStatus = text(result, 6);
        customer.verificationMethod = text(result, 7);
        customer.verificationReference = text(result, 8);
        customer.verifiedAt = text(result, 9);
        customer.verifiedBy = text(result, 10);
        customer.membershipType = text(result, 11);
        customer.membershipStatus = text(result, 12);
        customer.membershipStartsAt = text(result, 13);
        customer.membershipEndsAt = text(result, 14);
        customer.createdAt = text(result, 15);
        customer.createdBy = text(result, 16);
        return customer;
    }

    CustomerTransaction readTransaction(sql::Connection& connection,
                                        long long id)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT t.transaction_id, t.customer_id, t.transaction_type, "
                "t.description, CAST(t.amount AS CHAR), t.transaction_status, "
                "COALESCE(DATE_FORMAT(t.rental_due_date, '%Y-%m-%d'), ''), "
                "t.receipt_number, "
                "(SELECT COALESCE(SUM(p.amount), 0) FROM customer_payments p "
                "WHERE p.transaction_id=t.transaction_id "
                "AND p.payment_type='PAYMENT' AND p.payment_status='COMPLETED'), "
                "(SELECT COALESCE(SUM(p.amount), 0) FROM customer_payments p "
                "WHERE p.transaction_id=t.transaction_id "
                "AND p.payment_type='REFUND' AND p.payment_status='COMPLETED'), "
                "(SELECT COUNT(*) FROM customer_payments p "
                "WHERE p.transaction_id=t.transaction_id "
                "AND p.payment_status='PENDING'), "
                "DATE_FORMAT(t.created_at, '%Y-%m-%d %H:%i:%s'), "
                "u.full_name FROM customer_transactions t "
                "JOIN users u ON u.user_id=t.created_by "
                "WHERE t.transaction_id=?"));
        statement->setInt64(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw NotFoundError("Customer transaction not found.");

        CustomerTransaction transaction;
        transaction.id = result->getInt64(1);
        transaction.customerId = result->getInt(2);
        transaction.type = text(*result, 3);
        transaction.description = text(*result, 4);
        transaction.amountCents = cents(text(*result, 5));
        transaction.status = text(*result, 6);
        transaction.rentalDueDate = text(*result, 7);
        transaction.receiptNumber = text(*result, 8);
        const std::int64_t grossPaid = cents(text(*result, 9));
        const std::int64_t refunded = cents(text(*result, 10));
        const long long pending = result->getInt64(11);
        transaction.paidCents = grossPaid - refunded;
        transaction.createdAt = text(*result, 12);
        transaction.staffName = text(*result, 13);

        if (pending > 0 && transaction.paidCents < transaction.amountCents)
            transaction.paymentStatus = "PENDING";
        else if (grossPaid > 0 && refunded >= grossPaid)
            transaction.paymentStatus = "REFUNDED";
        else if (refunded > 0)
            transaction.paymentStatus = "PARTIALLY_REFUNDED";
        else if (transaction.amountCents == 0 ||
                 transaction.paidCents >= transaction.amountCents)
            transaction.paymentStatus = "PAID";
        else if (transaction.paidCents > 0)
            transaction.paymentStatus = "PARTIAL";
        else
            transaction.paymentStatus = "UNPAID";
        return transaction;
    }

    CustomerPayment readPayment(sql::ResultSet& result)
    {
        CustomerPayment payment;
        payment.id = result.getInt64(1);
        payment.transactionId = result.getInt64(2);
        payment.type = text(result, 3);
        payment.amountCents = cents(text(result, 4));
        payment.method = text(result, 5);
        payment.status = text(result, 6);
        payment.reference = text(result, 7);
        payment.createdAt = text(result, 8);
        payment.staffName = text(result, 9);
        return payment;
    }

    long long lastInsertId(sql::Connection& connection)
    {
        std::unique_ptr<sql::Statement> statement(connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(
            statement->executeQuery("SELECT LAST_INSERT_ID()"));
        if (!result->next())
            throw DatabaseError("Could not read the new record id.");
        return result->getInt64(1);
    }

    template <class F>
    auto transaction(sql::Connection& connection, F&& operation)
        -> decltype(operation())
    {
        connection.setAutoCommit(false);
        try
        {
            if constexpr (std::is_void_v<decltype(operation())>)
            {
                operation();
                connection.commit();
                connection.setAutoCommit(true);
            }
            else
            {
                auto result = operation();
                connection.commit();
                connection.setAutoCommit(true);
                return result;
            }
        }
        catch (...)
        {
            try
            {
                connection.rollback();
            }
            catch (const sql::SQLException& error)
            {
                throw DatabaseError(std::string("Customer transaction rollback failed: ") +
                                    error.what());
            }
            connection.setAutoCommit(true);
            throw;
        }
    }

    [[noreturn]] void translate(sql::SQLException& error)
    {
        if (error.getErrorCode() == 1062)
            throw ConstraintViolation("This receipt number already exists.");
        if (error.getErrorCode() == 1451 || error.getErrorCode() == 1452)
            throw ConstraintViolation(
                "The customer, transaction or responsible staff member could not be found.");
        if (error.getErrorCode() == 4025 || error.getErrorCode() == 3819)
            throw ConstraintViolation("The customer record violates a database constraint.");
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

    Customer fetchCustomer(sql::Connection& connection, int id)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                std::string(kCustomerSelect) + "WHERE c.customer_id=?"));
        statement->setInt(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw NotFoundError("Customer not found.");
        return readCustomer(*result);
    }

    struct TransactionTotals
    {
        std::int64_t amount{};
        std::int64_t paid{};
        std::int64_t pending{};
        std::int64_t refunded{};
        std::string status;
    };

    TransactionTotals lockTransaction(sql::Connection& connection,
                                      long long id)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT CAST(t.amount AS CHAR), t.transaction_status, "
                "(SELECT COALESCE(SUM(p.amount),0) FROM customer_payments p "
                "WHERE p.transaction_id=t.transaction_id "
                "AND p.payment_type='PAYMENT' "
                "AND p.payment_status='COMPLETED'), "
                "(SELECT COALESCE(SUM(p.amount),0) FROM customer_payments p "
                "WHERE p.transaction_id=t.transaction_id "
                "AND p.payment_type='PAYMENT' "
                "AND p.payment_status='PENDING'), "
                "(SELECT COALESCE(SUM(p.amount),0) FROM customer_payments p "
                "WHERE p.transaction_id=t.transaction_id "
                "AND p.payment_type='REFUND' "
                "AND p.payment_status='COMPLETED') "
                "FROM customer_transactions t WHERE t.transaction_id=? "
                "FOR UPDATE"));
        statement->setInt64(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw NotFoundError("Customer transaction not found.");
        return {cents(text(*result, 1)), cents(text(*result, 3)),
                cents(text(*result, 4)), cents(text(*result, 5)),
                text(*result, 2)};
    }

    void updateTransaction(sql::Connection& connection, long long id,
                           const std::string& status, int actorUserId)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "UPDATE customer_transactions SET transaction_status=?, "
                "updated_by=? WHERE transaction_id=?"));
        statement->setString(1, status);
        statement->setInt(2, actorUserId);
        statement->setInt64(3, id);
        statement->executeUpdate();
    }

    CustomerPayment fetchPayment(sql::Connection& connection, long long id)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT p.payment_id, p.transaction_id, p.payment_type, "
                "CAST(p.amount AS CHAR), p.payment_method, p.payment_status, "
                "p.payment_reference, "
                "DATE_FORMAT(p.created_at, '%Y-%m-%d %H:%i:%s'), u.full_name "
                "FROM customer_payments p JOIN users u "
                "ON u.user_id=p.recorded_by WHERE p.payment_id=?"));
        statement->setInt64(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw NotFoundError("Payment record not found.");
        return readPayment(*result);
    }
}

CustomerRepository::CustomerRepository(DatabaseConnection& database)
    : m_database(database)
{
}

std::vector<Customer> CustomerRepository::search(const std::string& query)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_database.get().prepareStatement(
                std::string(kCustomerSelect) +
                "WHERE (?='' OR LOWER(CONCAT(c.first_name, ' ', c.last_name, "
                "' ', c.email, ' ', c.phone, ' ', c.customer_id)) "
                "LIKE LOWER(?)) ORDER BY c.last_name, c.first_name, c.customer_id "
                "LIMIT 500"));
        statement->setString(1, query);
        statement->setString(2, "%" + query + "%");
        std::unique_ptr<sql::ResultSet> results(statement->executeQuery());
        std::vector<Customer> customers;
        while (results->next())
            customers.push_back(readCustomer(*results));
        return customers;
    });
}

Customer CustomerRepository::getCustomer(int id)
{
    return guarded([&] { return fetchCustomer(m_database.get(), id); });
}

Customer CustomerRepository::createCustomer(const Customer& customer,
                                            int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "INSERT INTO customers "
                    "(first_name, last_name, email, phone, created_by, updated_by) "
                    "VALUES (?, ?, ?, ?, ?, ?)"));
            statement->setString(1, customer.firstName);
            statement->setString(2, customer.lastName);
            statement->setString(3, customer.email);
            statement->setString(4, customer.phone);
            statement->setInt(5, actorUserId);
            statement->setInt(6, actorUserId);
            statement->executeUpdate();
            return fetchCustomer(connection,
                                 static_cast<int>(lastInsertId(connection)));
        });
    });
}

Customer CustomerRepository::updateVerification(
    int customerId, const std::string& status, const std::string& method,
    const std::string& reference, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE customers SET verification_status=?, "
                    "verification_method=IF(?='VERIFIED', ?, NULL), "
                    "verification_reference=IF(?='VERIFIED', ?, ''), "
                    "verified_by=IF(?='VERIFIED', ?, NULL), "
                    "verified_at=IF(?='VERIFIED', CURRENT_TIMESTAMP, NULL), "
                    "updated_by=? WHERE customer_id=?"));
            statement->setString(1, status);
            statement->setString(2, status);
            statement->setString(3, method);
            statement->setString(4, status);
            statement->setString(5, reference);
            statement->setString(6, status);
            statement->setInt(7, actorUserId);
            statement->setString(8, status);
            statement->setInt(9, actorUserId);
            statement->setInt(10, customerId);
            statement->executeUpdate();
            return fetchCustomer(connection, customerId);
        });
    });
}

Customer CustomerRepository::updateMembership(
    int customerId, const std::string& type, const std::string& status,
    const std::string& startsAt, const std::string& endsAt, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE customers SET membership_type=?, "
                    "membership_status=?, "
                    "membership_starts_at=NULLIF(?, ''), "
                    "membership_ends_at=NULLIF(?, ''), updated_by=? "
                    "WHERE customer_id=?"));
            statement->setString(1, type);
            statement->setString(2, status);
            statement->setString(3, startsAt);
            statement->setString(4, endsAt);
            statement->setInt(5, actorUserId);
            statement->setInt(6, customerId);
            statement->executeUpdate();
            return fetchCustomer(connection, customerId);
        });
    });
}

std::vector<CustomerTransaction> CustomerRepository::getTransactions(
    int customerId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT transaction_id FROM customer_transactions "
                "WHERE customer_id=? ORDER BY created_at DESC, transaction_id DESC "
                "LIMIT 500"));
        statement->setInt(1, customerId);
        std::unique_ptr<sql::ResultSet> results(statement->executeQuery());
        std::vector<long long> ids;
        while (results->next())
            ids.push_back(results->getInt64(1));
        std::vector<CustomerTransaction> transactions;
        transactions.reserve(ids.size());
        for (long long id : ids)
            transactions.push_back(readTransaction(connection, id));
        return transactions;
    });
}

CustomerTransaction CustomerRepository::createTransaction(
    const CustomerTransaction& transactionRecord, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "INSERT INTO customer_transactions "
                    "(customer_id, transaction_type, description, amount, "
                    "transaction_status, rental_due_date, created_by, updated_by) "
                    "VALUES (?, ?, ?, ?, 'OPEN', NULLIF(?, ''), ?, ?)"));
            statement->setInt(1, transactionRecord.customerId);
            statement->setString(2, transactionRecord.type);
            statement->setString(3, transactionRecord.description);
            statement->setString(
                4, Money::fromCents(transactionRecord.amountCents).toString());
            statement->setString(5, transactionRecord.rentalDueDate);
            statement->setInt(6, actorUserId);
            statement->setInt(7, actorUserId);
            statement->executeUpdate();
            const long long id = lastInsertId(connection);

            const std::string receipt =
                "R-" + std::string(8 - std::min<size_t>(
                    8, std::to_string(id).size()), '0') + std::to_string(id);
            std::unique_ptr<sql::PreparedStatement> receiptUpdate(
                connection.prepareStatement(
                    "UPDATE customer_transactions SET receipt_number=? "
                    "WHERE transaction_id=?"));
            receiptUpdate->setString(1, receipt);
            receiptUpdate->setInt64(2, id);
            receiptUpdate->executeUpdate();
            return readTransaction(connection, id);
        });
    });
}

CustomerTransaction CustomerRepository::updateTransactionStatus(
    long long transactionId, const std::string& status, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            const TransactionTotals totals =
                lockTransaction(connection, transactionId);
            if (totals.status == "CANCELLED")
                throw ValidationError("A cancelled transaction cannot be changed.");
            if (status == "CANCELLED" &&
                totals.paid - totals.refunded > 0)
                throw ValidationError(
                    "Refund the outstanding customer payment before cancelling.");
            if (totals.status == "COMPLETED")
            {
                if (status != "CANCELLED")
                    throw ValidationError("A completed transaction cannot be reopened.");
            }
            updateTransaction(connection, transactionId, status, actorUserId);
            if (status == "CANCELLED")
            {
                std::unique_ptr<sql::PreparedStatement> voidPending(
                    connection.prepareStatement(
                        "UPDATE customer_payments SET payment_status='VOID', "
                        "updated_by=? WHERE transaction_id=? "
                        "AND payment_type='PAYMENT' "
                        "AND payment_status='PENDING'"));
                voidPending->setInt(1, actorUserId);
                voidPending->setInt64(2, transactionId);
                voidPending->executeUpdate();
            }
            return readTransaction(connection, transactionId);
        });
    });
}

std::vector<CustomerPayment> CustomerRepository::getPayments(
    long long transactionId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_database.get().prepareStatement(
                "SELECT p.payment_id, p.transaction_id, p.payment_type, "
                "CAST(p.amount AS CHAR), p.payment_method, p.payment_status, "
                "p.payment_reference, "
                "DATE_FORMAT(p.created_at, '%Y-%m-%d %H:%i:%s'), u.full_name "
                "FROM customer_payments p JOIN users u "
                "ON u.user_id=p.recorded_by WHERE p.transaction_id=? "
                "ORDER BY p.created_at DESC, p.payment_id DESC"));
        statement->setInt64(1, transactionId);
        std::unique_ptr<sql::ResultSet> results(statement->executeQuery());
        std::vector<CustomerPayment> payments;
        while (results->next())
            payments.push_back(readPayment(*results));
        return payments;
    });
}

CustomerPayment CustomerRepository::updatePaymentStatus(
    long long paymentId, const std::string& status, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "SELECT transaction_id FROM customer_payments "
                    "WHERE payment_id=?"));
            statement->setInt64(1, paymentId);
            std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
            if (!result->next())
                throw NotFoundError("Payment record not found.");
            const long long transactionId = result->getInt64(1);
            const TransactionTotals totals =
                lockTransaction(connection, transactionId);
            std::unique_ptr<sql::PreparedStatement> lockedPayment(
                connection.prepareStatement(
                    "SELECT payment_type, payment_status "
                    "FROM customer_payments WHERE payment_id=? FOR UPDATE"));
            lockedPayment->setInt64(1, paymentId);
            std::unique_ptr<sql::ResultSet> lockedResult(
                lockedPayment->executeQuery());
            if (!lockedResult->next())
                throw NotFoundError("Payment record not found.");
            const std::string type = text(*lockedResult, 1);
            const std::string oldStatus = text(*lockedResult, 2);
            if (type != "PAYMENT" || oldStatus != "PENDING")
                throw ValidationError("Only pending payment records can be updated.");
            if (status == "COMPLETED")
            {
                if (totals.status == "CANCELLED")
                    throw ValidationError(
                        "A cancelled transaction cannot receive payment.");
                if (totals.paid + totals.pending > totals.amount)
                    throw ValidationError(
                        "Completing this payment would exceed the transaction amount.");
            }
            std::unique_ptr<sql::PreparedStatement> update(
                connection.prepareStatement(
                    "UPDATE customer_payments SET payment_status=?, "
                    "updated_by=? WHERE payment_id=?"));
            update->setString(1, status);
            update->setInt(2, actorUserId);
            update->setInt64(3, paymentId);
            update->executeUpdate();
            return fetchPayment(connection, paymentId);
        });
    });
}

CustomerPayment CustomerRepository::recordPayment(
    const CustomerPayment& payment, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_database.get();
        return transaction(connection, [&]
        {
            const TransactionTotals totals =
                lockTransaction(connection, payment.transactionId);
            if (totals.status == "CANCELLED")
                throw ValidationError(
                    "A cancelled transaction cannot receive a payment or refund.");
            if (payment.type == "PAYMENT" &&
                (payment.status == "COMPLETED" ||
                 payment.status == "PENDING"))
            {
                if (totals.paid + totals.pending + payment.amountCents >
                    totals.amount)
                    throw ValidationError(
                        "Payment total cannot exceed the transaction amount.");
            }
            else if (payment.amountCents > totals.paid - totals.refunded)
            {
                throw ValidationError(
                    "Refund amount cannot exceed completed, unrefunded payments.");
            }

            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "INSERT INTO customer_payments "
                    "(transaction_id, payment_type, amount, payment_method, "
                    "payment_status, payment_reference, recorded_by, updated_by) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
            statement->setInt64(1, payment.transactionId);
            statement->setString(2, payment.type);
            statement->setString(
                3, Money::fromCents(payment.amountCents).toString());
            statement->setString(4, payment.method);
            statement->setString(5, payment.status);
            statement->setString(6, payment.reference);
            statement->setInt(7, actorUserId);
            statement->setInt(8, actorUserId);
            statement->executeUpdate();
            return fetchPayment(connection, lastInsertId(connection));
        });
    });
}
