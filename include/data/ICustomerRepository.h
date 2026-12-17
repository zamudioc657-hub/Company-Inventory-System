#pragma once

#include <string>
#include <vector>

#include "data/RepositoryErrors.h"
#include "domain/Customer.h"

class ICustomerRepository
{
public:
    virtual ~ICustomerRepository() = default;

    virtual std::vector<Customer> search(const std::string& query) = 0;
    virtual Customer getCustomer(int id) = 0;
    virtual Customer createCustomer(const Customer& customer,
                                    int actorUserId) = 0;
    virtual Customer updateVerification(
        int customerId, const std::string& status,
        const std::string& method, const std::string& reference,
        int actorUserId) = 0;
    virtual Customer updateMembership(
        int customerId, const std::string& type,
        const std::string& status, const std::string& startsAt,
        const std::string& endsAt, int actorUserId) = 0;
    virtual std::vector<CustomerTransaction> getTransactions(
        int customerId) = 0;
    virtual CustomerTransaction createTransaction(
        const CustomerTransaction& transaction, int actorUserId) = 0;
    virtual CustomerTransaction updateTransactionStatus(
        long long transactionId, const std::string& status,
        int actorUserId) = 0;
    virtual std::vector<CustomerPayment> getPayments(
        long long transactionId) = 0;
    virtual CustomerPayment updatePaymentStatus(
        long long paymentId, const std::string& status,
        int actorUserId) = 0;
    virtual CustomerPayment recordPayment(const CustomerPayment& payment,
                                          int actorUserId) = 0;
};
