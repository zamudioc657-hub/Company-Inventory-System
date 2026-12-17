#pragma once

#include <string>
#include <utility>
#include <vector>

#include "../core/Json.h"
#include "../repositories/ProductRepository.h"
#include "../repositories/RentalRepository.h"
#include "../repositories/SaleRepository.h"
#include "../repositories/SettingsRepository.h"
#include "AuthService.h"

struct CheckoutRequest {
    std::vector<std::pair<long long, long long>> lines;  // product id, quantity
    std::string paymentMethod = "Cash";    // Cash / Card / E-Wallet / Online Banking / Other
    std::string paymentTerms = "full";     // full / partial / unpaid (the last two need a member)
    long long receivedCents = 0;
    std::string notes;
    long long memberId = 0;                // 0 = walk-in customer
    std::string transactionType;           // optional; if given it must match what the lines make it
    bool requireFirearm = false;           // set for requests from the app: no sale without a firearm
    std::vector<SaleExtra> extras;         // type, refId, quantity, dueAt; names and prices come from the database
};

class SalesService {
public:
    SalesService(Database& db, ProductRepository& products, SaleRepository& sales, SettingsRepository& settings)
        : db_(db), products_(products), sales_(sales), settings_(settings), rentals_(db) {}

    static CheckoutRequest parseRequest(const Json& body);

    // Validates, saves the sale, deducts stock and creates the receipt in one
    // database transaction. Prices always come from the database, never from the client.
    Sale checkout(const AuthUser& actor, const CheckoutRequest& req);

    std::vector<Sale> list(const AuthUser& actor, SaleFilter filter);
    Sale get(const AuthUser& actor, long long id);
    // Records a later payment toward the balance of a partially paid or unpaid sale.
    Sale addPayment(const AuthUser& actor, long long id, const Json& body);
    Sale voidSale(const AuthUser& actor, long long id, const std::string& reason);

    Json companyInfo();

private:
    void addExtras(Sale& sale, const std::vector<SaleExtra>& wanted, const std::string& now);
    bool hasFirearm(const std::vector<SaleExtra>& extras);  // rented, or the customer's own

    Database& db_;
    ProductRepository& products_;
    SaleRepository& sales_;
    SettingsRepository& settings_;
    RentalRepository rentals_;
};
