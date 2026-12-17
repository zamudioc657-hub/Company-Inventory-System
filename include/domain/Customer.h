#pragma once

#include <cstdint>
#include <string>

struct Customer
{
    int id{};
    std::string firstName;
    std::string lastName;
    std::string email;
    std::string phone;
    std::string verificationStatus = "NOT_VERIFIED";
    std::string verificationMethod;
    std::string verificationReference;
    std::string verifiedAt;
    std::string verifiedBy;
    std::string membershipType;
    std::string membershipStatus = "NONE";
    std::string membershipStartsAt;
    std::string membershipEndsAt;
    std::string createdAt;
    std::string createdBy;
};

struct CustomerTransaction
{
    long long id{};
    int customerId{};
    std::string type;
    std::string description;
    std::int64_t amountCents{};
    std::string status = "OPEN";
    std::string rentalDueDate;
    std::string receiptNumber;
    std::string paymentStatus = "UNPAID";
    std::int64_t paidCents{};
    std::string createdAt;
    std::string staffName;
};

struct CustomerPayment
{
    long long id{};
    long long transactionId{};
    std::string type = "PAYMENT";
    std::int64_t amountCents{};
    std::string method;
    std::string status = "COMPLETED";
    std::string reference;
    std::string createdAt;
    std::string staffName;
};
