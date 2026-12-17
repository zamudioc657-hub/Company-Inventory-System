#pragma once

#include "data/DatabaseConnection.h"
#include "data/ICustomerRepository.h"

class CustomerRepository final : public ICustomerRepository
{
public:
    explicit CustomerRepository(DatabaseConnection& database);

    std::vector<Customer> search(const std::string& query) override;
    Customer getCustomer(int id) override;
    Customer createCustomer(const Customer& customer,
                            int actorUserId) override;
    Customer updateVerification(int customerId, const std::string& status,
                                const std::string& method,
                                const std::string& reference,
                                int actorUserId) override;
    Customer updateMembership(int customerId, const std::string& type,
                              const std::string& status,
                              const std::string& startsAt,
                              const std::string& endsAt,
                              int actorUserId) override;
    std::vector<CustomerTransaction> getTransactions(int customerId) override;
    CustomerTransaction createTransaction(
        const CustomerTransaction& transaction, int actorUserId) override;
    CustomerTransaction updateTransactionStatus(
        long long transactionId, const std::string& status,
        int actorUserId) override;
    std::vector<CustomerPayment> getPayments(long long transactionId) override;
    CustomerPayment updatePaymentStatus(long long paymentId,
                                        const std::string& status,
                                        int actorUserId) override;
    CustomerPayment recordPayment(const CustomerPayment& payment,
                                  int actorUserId) override;

private:
    DatabaseConnection& m_database;
};
