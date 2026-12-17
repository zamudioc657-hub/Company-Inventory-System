#include <doctest/doctest.h>

#include "application/CustomerService.h"
#include "application/ServiceErrors.h"

namespace
{
    class FakeCustomers : public ICustomerRepository
    {
    public:
        Customer customer;
        CustomerTransaction transaction;
        CustomerPayment payment;
        int lastActor{};
        int transactionCalls{};
        int paymentCalls{};

        std::vector<Customer> search(const std::string&) override { return {}; }
        Customer getCustomer(int) override { return customer; }
        Customer createCustomer(const Customer& value, int actor) override
        {
            customer = value;
            lastActor = actor;
            customer.id = 1;
            return customer;
        }
        Customer updateVerification(int, const std::string&, const std::string&,
                                    const std::string&, int actor) override
        {
            lastActor = actor;
            return customer;
        }
        Customer updateMembership(int, const std::string&, const std::string&,
                                  const std::string&, const std::string&,
                                  int actor) override
        {
            lastActor = actor;
            return customer;
        }
        std::vector<CustomerTransaction> getTransactions(int) override
        {
            return {};
        }
        CustomerTransaction createTransaction(
            const CustomerTransaction& value, int actor) override
        {
            transaction = value;
            lastActor = actor;
            ++transactionCalls;
            return transaction;
        }
        CustomerTransaction updateTransactionStatus(
            long long, const std::string&, int actor) override
        {
            lastActor = actor;
            return transaction;
        }
        std::vector<CustomerPayment> getPayments(long long) override
        {
            return {};
        }
        CustomerPayment updatePaymentStatus(
            long long, const std::string&, int actor) override
        {
            lastActor = actor;
            return payment;
        }
        CustomerPayment recordPayment(const CustomerPayment& value,
                                      int actor) override
        {
            payment = value;
            lastActor = actor;
            ++paymentCalls;
            return payment;
        }
    };
}

TEST_CASE("customer registration trims contact details and records staff")
{
    FakeCustomers repository;
    CustomerService service(repository);
    Customer customer;
    customer.firstName = "  Ada ";
    customer.lastName = " Lovelace  ";
    customer.email = " ada@example.test ";
    customer.phone = " 555-0100 ";

    const Customer created = service.createCustomer(customer, 7);
    CHECK(created.id == 1);
    CHECK(repository.customer.firstName == "Ada");
    CHECK(repository.customer.lastName == "Lovelace");
    CHECK(repository.customer.email == "ada@example.test");
    CHECK(repository.lastActor == 7);
}

TEST_CASE("customer rental must have a valid due date before persistence")
{
    FakeCustomers repository;
    CustomerService service(repository);
    CustomerTransaction rental;
    rental.customerId = 1;
    rental.type = "RENTAL";
    rental.description = "Range equipment rental";
    rental.amountCents = 1250;

    CHECK_THROWS_AS(service.createTransaction(rental, 2), ValidationError);
    CHECK(repository.transactionCalls == 0);

    rental.rentalDueDate = "2026-02-28";
    CHECK(service.createTransaction(rental, 2).type == "RENTAL");
    CHECK(repository.transactionCalls == 1);
    CHECK(repository.lastActor == 2);
}

TEST_CASE("customer verification and payment inputs are constrained")
{
    FakeCustomers repository;
    CustomerService service(repository);

    CHECK_THROWS_AS(
        service.updateVerification(1, "VERIFIED", "", "", 3),
        ValidationError);
    CHECK_THROWS_AS(
        service.updateMembership(1, "Annual", "ACTIVE", "2026-02-30", "", 3),
        ValidationError);

    CustomerPayment payment;
    payment.transactionId = 10;
    payment.amountCents = 0;
    payment.method = "CASH";
    CHECK_THROWS_AS(service.recordPayment(payment, 3), ValidationError);
    CHECK(repository.paymentCalls == 0);
}

TEST_CASE("range transaction validation rejects unsupported types and amounts")
{
    FakeCustomers repository;
    CustomerService service(repository);
    CustomerTransaction transaction;
    transaction.customerId = 1;
    transaction.type = "SERVICE";
    transaction.description = "Range time";
    transaction.amountCents = -100;
    CHECK_THROWS_AS(service.createTransaction(transaction, 1), ValidationError);
    transaction.amountCents = 0;
    transaction.type = "STOCK_OUT";
    CHECK_THROWS_AS(service.createTransaction(transaction, 1), ValidationError);
    CHECK(repository.transactionCalls == 0);
}
