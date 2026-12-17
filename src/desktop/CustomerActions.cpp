#include "desktop/CustomerActions.h"

#include <cmath>
#include <limits>
#include <string>
#include <utility>

#include "domain/Money.h"
#include "application/ServiceErrors.h"

namespace
{
    std::string stringValue(const json::Value& data, const char* key,
                            const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return {};
        if (!value->isString())
            throw ValidationError(std::string(label) + " must be text.");
        return value->string;
    }

    std::string requiredString(const json::Value& data, const char* key,
                               const char* label)
    {
        std::string value = stringValue(data, key, label);
        if (value.empty())
            throw ValidationError(std::string(label) + " is required.");
        return value;
    }

    int requiredInt(const json::Value& data, const char* key,
                    const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 1 ||
            value->number > std::numeric_limits<int>::max())
            throw ValidationError(std::string(label) +
                                  " must be a positive whole number.");
        return static_cast<int>(value->number);
    }

    long long requiredLong(const json::Value& data, const char* key,
                           const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 1 || value->number > 9007199254740991.0)
            throw ValidationError(std::string(label) +
                                  " must be a positive whole number.");
        return static_cast<long long>(value->number);
    }

    long long requiredAmount(const json::Value& data)
    {
        const std::string amount =
            requiredString(data, "amount", "Amount");
        const auto parsed = Money::parse(amount);
        if (!parsed || parsed->cents() < 0 ||
            parsed->cents() > 99999999999LL)
            throw ValidationError("Enter a valid amount with at most two decimal places.");
        return parsed->cents();
    }

    int actorId(const json::Value& data,
                const CustomerUserProvider& userProvider)
    {
        const std::string token =
            stringValue(data, "sessionToken", "Session token");
        if (token.empty())
            throw ValidationError("Authentication required.");
        return userProvider(token).id;
    }

    std::string toJson(const Customer& customer)
    {
        return "{\"id\":" + std::to_string(customer.id) +
               ",\"firstName\":" + json::quote(customer.firstName) +
               ",\"lastName\":" + json::quote(customer.lastName) +
               ",\"email\":" + json::quote(customer.email) +
               ",\"phone\":" + json::quote(customer.phone) +
               ",\"verificationStatus\":" +
               json::quote(customer.verificationStatus) +
               ",\"verificationMethod\":" +
               json::quote(customer.verificationMethod) +
               ",\"verificationReference\":" +
               json::quote(customer.verificationReference) +
               ",\"verifiedAt\":" + json::quote(customer.verifiedAt) +
               ",\"verifiedBy\":" + json::quote(customer.verifiedBy) +
               ",\"membershipType\":" +
               json::quote(customer.membershipType) +
               ",\"membershipStatus\":" +
               json::quote(customer.membershipStatus) +
               ",\"membershipStartsAt\":" +
               json::quote(customer.membershipStartsAt) +
               ",\"membershipEndsAt\":" +
               json::quote(customer.membershipEndsAt) +
               ",\"createdAt\":" + json::quote(customer.createdAt) +
               ",\"createdBy\":" + json::quote(customer.createdBy) + "}";
    }

    std::string toJson(const CustomerTransaction& transaction)
    {
        return "{\"id\":" + std::to_string(transaction.id) +
               ",\"customerId\":" + std::to_string(transaction.customerId) +
               ",\"type\":" + json::quote(transaction.type) +
               ",\"description\":" + json::quote(transaction.description) +
               ",\"amount\":" +
               json::quote(Money::fromCents(transaction.amountCents).toString()) +
               ",\"status\":" + json::quote(transaction.status) +
               ",\"rentalDueDate\":" +
               json::quote(transaction.rentalDueDate) +
               ",\"receiptNumber\":" +
               json::quote(transaction.receiptNumber) +
               ",\"paymentStatus\":" +
               json::quote(transaction.paymentStatus) +
               ",\"paidAmount\":" +
               json::quote(Money::fromCents(transaction.paidCents).toString()) +
               ",\"createdAt\":" + json::quote(transaction.createdAt) +
               ",\"staffName\":" + json::quote(transaction.staffName) + "}";
    }

    std::string toJson(const CustomerPayment& payment)
    {
        return "{\"id\":" + std::to_string(payment.id) +
               ",\"transactionId\":" +
               std::to_string(payment.transactionId) +
               ",\"type\":" + json::quote(payment.type) +
               ",\"amount\":" +
               json::quote(Money::fromCents(payment.amountCents).toString()) +
               ",\"method\":" + json::quote(payment.method) +
               ",\"status\":" + json::quote(payment.status) +
               ",\"reference\":" + json::quote(payment.reference) +
               ",\"createdAt\":" + json::quote(payment.createdAt) +
               ",\"staffName\":" + json::quote(payment.staffName) + "}";
    }

    template <class Items, class Convert>
    std::string arrayJson(const Items& values, Convert convert)
    {
        std::string result = "[";
        bool first = true;
        for (const auto& value : values)
        {
            if (!first)
                result += ',';
            first = false;
            result += convert(value);
        }
        return result + "]";
    }
}

void registerCustomerActions(MessageHandler& handler,
                             CustomerServiceProvider serviceProvider,
                             CustomerUserProvider userProvider)
{
    handler.registerAction(
        "search_customers",
        [serviceProvider](const json::Value& data)
        {
            return "{\"customers\":" + arrayJson(
                serviceProvider().search(stringValue(data, "query", "Search")),
                [](const Customer& customer) { return toJson(customer); }) + "}";
        });

    handler.registerAction(
        "get_customer",
        [serviceProvider](const json::Value& data)
        { return toJson(serviceProvider().getCustomer(
              requiredInt(data, "customerId", "Customer id"))); });

    handler.registerAction(
        "create_customer",
        [serviceProvider, userProvider](const json::Value& data)
        {
            Customer customer;
            customer.firstName =
                requiredString(data, "firstName", "First name");
            customer.lastName =
                requiredString(data, "lastName", "Last name");
            customer.email = stringValue(data, "email", "Email");
            customer.phone = stringValue(data, "phone", "Phone");
            return toJson(serviceProvider().createCustomer(
                std::move(customer), actorId(data, userProvider)));
        });

    handler.registerAction(
        "update_customer_verification",
        [serviceProvider, userProvider](const json::Value& data)
        {
            return toJson(serviceProvider().updateVerification(
                requiredInt(data, "customerId", "Customer id"),
                requiredString(data, "status", "Verification status"),
                stringValue(data, "method", "Verification method"),
                stringValue(data, "reference", "Verification reference"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "update_customer_membership",
        [serviceProvider, userProvider](const json::Value& data)
        {
            return toJson(serviceProvider().updateMembership(
                requiredInt(data, "customerId", "Customer id"),
                stringValue(data, "type", "Membership type"),
                requiredString(data, "status", "Membership status"),
                stringValue(data, "startsAt", "Membership start date"),
                stringValue(data, "endsAt", "Membership end date"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "get_customer_transactions",
        [serviceProvider](const json::Value& data)
        {
            const int customerId =
                requiredInt(data, "customerId", "Customer id");
            return "{\"transactions\":" + arrayJson(
                serviceProvider().getTransactions(customerId),
                [](const CustomerTransaction& transaction)
                { return toJson(transaction); }) + "}";
        });

    handler.registerAction(
        "create_customer_transaction",
        [serviceProvider, userProvider](const json::Value& data)
        {
            CustomerTransaction transaction;
            transaction.customerId =
                requiredInt(data, "customerId", "Customer id");
            transaction.type = requiredString(data, "type", "Transaction type");
            transaction.description =
                requiredString(data, "description", "Description");
            transaction.amountCents = requiredAmount(data);
            transaction.rentalDueDate =
                stringValue(data, "rentalDueDate", "Rental due date");
            return toJson(serviceProvider().createTransaction(
                std::move(transaction), actorId(data, userProvider)));
        });

    handler.registerAction(
        "update_customer_transaction_status",
        [serviceProvider, userProvider](const json::Value& data)
        {
            return toJson(serviceProvider().updateTransactionStatus(
                requiredLong(data, "transactionId", "Transaction id"),
                requiredString(data, "status", "Transaction status"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "get_customer_payments",
        [serviceProvider](const json::Value& data)
        {
            const long long transactionId =
                requiredLong(data, "transactionId", "Transaction id");
            return "{\"payments\":" + arrayJson(
                serviceProvider().getPayments(transactionId),
                [](const CustomerPayment& payment) { return toJson(payment); }) +
                   "}";
        });

    handler.registerAction(
        "update_customer_payment_status",
        [serviceProvider, userProvider](const json::Value& data)
        {
            return toJson(serviceProvider().updatePaymentStatus(
                requiredLong(data, "paymentId", "Payment id"),
                requiredString(data, "status", "Payment status"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "record_customer_payment",
        [serviceProvider, userProvider](const json::Value& data)
        {
            CustomerPayment payment;
            payment.transactionId =
                requiredLong(data, "transactionId", "Transaction id");
            payment.type = requiredString(data, "type", "Payment type");
            payment.amountCents = requiredAmount(data);
            payment.method = requiredString(data, "method", "Payment method");
            payment.status = requiredString(data, "status", "Payment status");
            payment.reference =
                stringValue(data, "reference", "Payment reference");
            return toJson(serviceProvider().recordPayment(
                std::move(payment), actorId(data, userProvider)));
        });
}
