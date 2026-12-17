#pragma once

#include <string>
#include <vector>

#include "data/ICustomerRepository.h"

class CustomerService
{
public:
    explicit CustomerService(ICustomerRepository& repository);

    std::vector<Customer> search(const std::string& query);
    Customer getCustomer(int id);
    Customer createCustomer(Customer customer, int actorUserId);
    Customer updateVerification(int customerId, std::string status,
                                std::string method, std::string reference,
                                int actorUserId);
    Customer updateMembership(int customerId, std::string type,
                              std::string status, std::string startsAt,
                              std::string endsAt, int actorUserId);
    std::vector<CustomerTransaction> getTransactions(int customerId);
    CustomerTransaction createTransaction(
        CustomerTransaction transaction, int actorUserId);
    CustomerTransaction updateTransactionStatus(
        long long transactionId, std::string status, int actorUserId);
    std::vector<CustomerPayment> getPayments(long long transactionId);
    CustomerPayment updatePaymentStatus(long long paymentId,
                                        std::string status, int actorUserId);
    CustomerPayment recordPayment(CustomerPayment payment, int actorUserId);

private:
    ICustomerRepository& m_repository;
};
