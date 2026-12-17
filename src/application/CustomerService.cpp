#include "application/CustomerService.h"

#include <chrono>

#include "application/ServiceErrors.h"

namespace
{
    std::string trim(std::string value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    bool validDate(const std::string& value)
    {
        if (value.size() != 10 || value[4] != '-' || value[7] != '-')
            return false;
        for (size_t i = 0; i < value.size(); ++i)
            if (i != 4 && i != 7 &&
                (value[i] < '0' || value[i] > '9'))
                return false;
        int year = 0;
        int month = 0;
        int day = 0;
        try
        {
            year = std::stoi(value.substr(0, 4));
            month = std::stoi(value.substr(5, 2));
            day = std::stoi(value.substr(8, 2));
        }
        catch (const std::exception&)
        {
            return false;
        }
        const std::chrono::year_month_day date{
            std::chrono::year{year},
            std::chrono::month{static_cast<unsigned>(month)},
            std::chrono::day{static_cast<unsigned>(day)}};
        return date.ok();
    }

    void actor(int actorUserId)
    {
        if (actorUserId <= 0)
            throw ValidationError("Authentication required.");
    }
}

CustomerService::CustomerService(ICustomerRepository& repository)
    : m_repository(repository)
{
}

std::vector<Customer> CustomerService::search(const std::string& rawQuery)
{
    const std::string query = trim(rawQuery);
    if (query.size() > 150)
        throw ValidationError("Search text must be at most 150 characters.");
    return m_repository.search(query);
}

Customer CustomerService::getCustomer(int id)
{
    if (id <= 0)
        throw ValidationError("Customer id must be greater than zero.");
    return m_repository.getCustomer(id);
}

Customer CustomerService::createCustomer(Customer customer, int actorUserId)
{
    actor(actorUserId);
    customer.firstName = trim(std::move(customer.firstName));
    customer.lastName = trim(std::move(customer.lastName));
    customer.email = trim(std::move(customer.email));
    customer.phone = trim(std::move(customer.phone));
    if (customer.firstName.empty() || customer.firstName.size() > 100)
        throw ValidationError("First name is required and must be at most 100 characters.");
    if (customer.lastName.empty() || customer.lastName.size() > 100)
        throw ValidationError("Last name is required and must be at most 100 characters.");
    if (customer.email.size() > 254 ||
        (!customer.email.empty() &&
         (customer.email.find('@') == std::string::npos ||
          customer.email.find_first_of("\r\n\t ") != std::string::npos)))
        throw ValidationError("Enter a valid email address.");
    if (customer.phone.size() > 50)
        throw ValidationError("Phone number must be at most 50 characters.");
    return m_repository.createCustomer(customer, actorUserId);
}

Customer CustomerService::updateVerification(
    int customerId, std::string status, std::string method,
    std::string reference, int actorUserId)
{
    actor(actorUserId);
    if (customerId <= 0)
        throw ValidationError("Customer id must be greater than zero.");
    method = trim(std::move(method));
    reference = trim(std::move(reference));
    if (status != "NOT_VERIFIED" && status != "VERIFIED" &&
        status != "REJECTED")
        throw ValidationError("Verification status is invalid.");
    if (status == "VERIFIED" &&
        method != "GOVERNMENT_ID" && method != "PASSPORT" && method != "OTHER")
        throw ValidationError("Choose a valid verification method.");
    if (status != "VERIFIED")
    {
        method.clear();
        reference.clear();
    }
    if (reference.size() > 100)
        throw ValidationError("Verification reference must be at most 100 characters.");
    return m_repository.updateVerification(
        customerId, status, method, reference, actorUserId);
}

Customer CustomerService::updateMembership(
    int customerId, std::string type, std::string status,
    std::string startsAt, std::string endsAt, int actorUserId)
{
    actor(actorUserId);
    if (customerId <= 0)
        throw ValidationError("Customer id must be greater than zero.");
    type = trim(std::move(type));
    if (status != "NONE" && status != "ACTIVE" && status != "SUSPENDED" &&
        status != "EXPIRED")
        throw ValidationError("Membership status is invalid.");
    if (status == "NONE")
    {
        type.clear();
        startsAt.clear();
        endsAt.clear();
    }
    else if (type.empty() || type.size() > 100)
    {
        throw ValidationError("Membership type is required and must be at most 100 characters.");
    }
    if ((!startsAt.empty() && !validDate(startsAt)) ||
        (!endsAt.empty() && !validDate(endsAt)))
        throw ValidationError("Membership dates must be valid calendar dates.");
    if (!startsAt.empty() && !endsAt.empty() && endsAt < startsAt)
        throw ValidationError("Membership end date cannot be before its start date.");
    return m_repository.updateMembership(
        customerId, type, status, startsAt, endsAt, actorUserId);
}

std::vector<CustomerTransaction> CustomerService::getTransactions(
    int customerId)
{
    if (customerId <= 0)
        throw ValidationError("Customer id must be greater than zero.");
    return m_repository.getTransactions(customerId);
}

CustomerTransaction CustomerService::createTransaction(
    CustomerTransaction transaction, int actorUserId)
{
    actor(actorUserId);
    if (transaction.customerId <= 0)
        throw ValidationError("Customer id must be greater than zero.");
    if (transaction.type != "SALE" && transaction.type != "SERVICE" &&
        transaction.type != "RENTAL")
        throw ValidationError("Transaction type must be SALE, SERVICE or RENTAL.");
    transaction.description = trim(std::move(transaction.description));
    if (transaction.description.empty() || transaction.description.size() > 500)
        throw ValidationError("Description is required and must be at most 500 characters.");
    if (transaction.amountCents < 0 ||
        transaction.amountCents > 99999999999LL)
        throw ValidationError("Amount must be between 0.00 and 999999999.99.");
    if (transaction.type == "RENTAL")
    {
        if (transaction.rentalDueDate.empty() ||
            !validDate(transaction.rentalDueDate))
            throw ValidationError("A valid due date is required for equipment rentals.");
    }
    else if (!transaction.rentalDueDate.empty())
    {
        throw ValidationError("A rental due date can only be used for a rental.");
    }
    return m_repository.createTransaction(transaction, actorUserId);
}

CustomerTransaction CustomerService::updateTransactionStatus(
    long long transactionId, std::string status, int actorUserId)
{
    actor(actorUserId);
    if (transactionId <= 0)
        throw ValidationError("Transaction id must be greater than zero.");
    if (status != "COMPLETED" && status != "CANCELLED")
        throw ValidationError("Transaction status must be COMPLETED or CANCELLED.");
    return m_repository.updateTransactionStatus(
        transactionId, status, actorUserId);
}

std::vector<CustomerPayment> CustomerService::getPayments(long long transactionId)
{
    if (transactionId <= 0)
        throw ValidationError("Transaction id must be greater than zero.");
    return m_repository.getPayments(transactionId);
}

CustomerPayment CustomerService::updatePaymentStatus(
    long long paymentId, std::string status, int actorUserId)
{
    actor(actorUserId);
    if (paymentId <= 0)
        throw ValidationError("Payment id must be greater than zero.");
    if (status != "COMPLETED" && status != "FAILED" && status != "VOID")
        throw ValidationError("Payment status must be COMPLETED, FAILED or VOID.");
    return m_repository.updatePaymentStatus(paymentId, status, actorUserId);
}

CustomerPayment CustomerService::recordPayment(
    CustomerPayment payment, int actorUserId)
{
    actor(actorUserId);
    if (payment.transactionId <= 0)
        throw ValidationError("Transaction id must be greater than zero.");
    if (payment.type != "PAYMENT" && payment.type != "REFUND")
        throw ValidationError("Payment type must be PAYMENT or REFUND.");
    if (payment.amountCents <= 0 ||
        payment.amountCents > 99999999999LL)
        throw ValidationError("Payment amount must be greater than 0.00.");
    if (payment.method != "CASH" && payment.method != "CARD" &&
        payment.method != "BANK_TRANSFER" && payment.method != "OTHER")
        throw ValidationError("Payment method is invalid.");
    if (payment.status != "PENDING" && payment.status != "COMPLETED" &&
        payment.status != "FAILED" && payment.status != "VOID")
        throw ValidationError("Payment status is invalid.");
    payment.reference = trim(std::move(payment.reference));
    if (payment.reference.size() > 100)
        throw ValidationError("Payment reference must be at most 100 characters.");
    if (payment.type == "REFUND")
    {
        if (payment.status != "COMPLETED")
            throw ValidationError("Refunds must be recorded as completed.");
        payment.status = "COMPLETED";
    }
    return m_repository.recordPayment(payment, actorUserId);
}
