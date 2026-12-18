#pragma once

#include <string>
#include <vector>

#include "../core/Json.h"

// All money values are kept in cents inside the app and only turned into
// decimals when they leave through JSON / CSV.

struct User {
    long long id = 0;
    std::string username, fullName, email, passwordHash;
    std::string photo, phone;
    long long roleId = 0;
    std::string roleCode, roleName, status, createdAt, lastLogin;
};

// Sits under one category (for example ".22" under Ammunition, or "Pistol" under Rental Firearms).
struct Subcategory {
    long long id = 0, categoryId = 0;
    std::string name, description, createdAt;
    long long productCount = 0;  // active products
};

struct Category {
    long long id = 0;
    std::string name, description, createdAt;
    std::string image;  // path of the picture under /uploads, empty = default picture
    std::string inventoryType = "general";  // general / ammunition / rental
    long long productCount = 0;
    std::vector<Subcategory> subcategories;
};

struct Supplier {
    long long id = 0;
    std::string name, contactPerson, phone, email, address, status, registeredAt;
    std::string photo;  // path under /uploads, empty = no picture
    long long productCount = 0;
};

// A daily sales report file submitted by a staff member.
struct StaffReport {
    long long id = 0, userId = 0, fileSize = 0;
    std::string staffName, reportDate, fileName, fileType, fileHash, note, status, submittedAt;
    std::string reviewerName, reviewedAt, reviewReason;
    long long replacesId = 0;  // the rejected report this one corrects
    std::string lateReason;    // required when submitted after the sales date
    std::string dateCheck = "unchecked";  // "matched" when the file states the same date as the sales date
    std::string submitterRole;              // role code of the person who submitted it
    bool resultSeen = true;
};

struct Member {
    long long id = 0;
    std::string memberNo, fullName, phone, email, photo, notes, status, createdAt, updatedAt;
    std::string customerType = "member";  // member / walkin
    std::string idType, idNumber, ltapNo, ltoNo, firearmValidity, firearmLicenseNo;
    long long transactionCount = 0;  // completed transactions
    long long spentCents = 0;        // completed transactions only
    bool hasIdNumber = false;  // summaries only need presence, never the number
    bool regularFlag = false;  // registered as a regular customer by staff, before any transactions
    // a walk-in who was registered as regular, or who has completed two transactions (counted from the sales)
    static const long long kRegularAfter = 2;
    bool regular() const { return customerType == "walkin" && (regularFlag || transactionCount >= kRegularAfter); }
};

// One line of "what this member bought": a product with its totals over completed transactions.
struct MemberProductUse {
    long long productId = 0;  // 0 if the product was removed later
    std::string sku, name, lastUsed;
    long long quantity = 0, spentCents = 0, timesBought = 0;
};

struct Product {
    long long id = 0;
    std::string sku, name;
    long long categoryId = 0;
    std::string categoryName, inventoryType;
    long long subcategoryId = 0;  // 0 = none
    std::string subcategoryName;
    long long supplierId = 0;  // 0 = none
    std::string supplierName;
    std::string description, image;
    long long purchaseCents = 0, sellingCents = 0;
    long long quantity = 0, minStock = 0;
    std::string unit, status, createdAt, updatedAt;

    std::string stockStatus() const;  // in_stock / low_stock / out_of_stock
};

struct StockMovement {
    long long id = 0, productId = 0, userId = 0;
    std::string productName, productSku, userName;
    std::string type;
    long long change = 0, after = 0;
    std::string reason, reference, createdAt;
};

struct SaleItem {
    long long id = 0, saleId = 0, productId = 0;
    std::string sku, name;
    long long quantity = 0, unitCents = 0, subtotalCents = 0;
};

// A sale line that is not a stocked product: a service, a rented company asset, or the member's own gear.
struct SaleExtra {
    std::string type;     // service / rental / member_owned
    long long refId = 0;  // services.id, rental_assets.id or member_equipment.id
    std::string name, dueAt;
    long long quantity = 1, unitCents = 0, subtotalCents = 0;
};

struct ServiceItem {
    long long id = 0, priceCents = 0;
    std::string name, status;
};

struct RentalAsset {
    long long id = 0, rateCents = 0;
    std::string code, name, status;  // active / maintenance / retired
    std::string type = "other";
    std::string caliber;  // e.g. "9mm", ".45 ACP", "12 gauge"; empty when not recorded
    long long units = 1, rentedUnits = 0;  // rentedUnits = open rentals, never stored
    bool rented = false;                    // true when every unit is out
};

struct MemberEquipment {
    long long id = 0, memberId = 0;
    std::string description, serialNo;
    std::string type = "other";
    std::string model, ltopfExpiry, ltopfControlNo;  // gun info, required for firearms
    std::string caliber, notes, memberName, memberNo, createdAt;  // the last three are filled when listing every customer's equipment
};

struct Rental {
    long long id = 0, assetId = 0, saleId = 0, memberId = 0;
    std::string assetCode, assetName, memberName, transactionNo;
    std::string startedAt, dueAt, returnedAt, returnNotes, status;  // out / returned / cancelled
    std::string releasedBy, returnedBy;  // the staff member who handed it out (the sale) and who took it back
    bool damaged = false;
    std::string damageNotes, damageStatus;  // damageStatus: "" / open / repaired
    long long damageCostCents = 0;
};

// Money received for, or given back on, a sale.
struct Payment {
    std::string kind, method, staffName, createdAt;  // kind: payment / refund
    long long amountCents = 0;
};

struct Sale {
    std::vector<SaleExtra> extras;
    std::vector<Payment> payments;
    std::string paymentStatus = "paid";  // paid / partial / unpaid / refunded
    long long paidCents = 0;             // money currently held for this sale
    long long id = 0;
    std::string transactionNo, receiptNo;
    long long userId = 0;
    std::string staffName;
    std::string paymentMethod;
    std::string transactionType = "sale";  // sale / rental / service
    long long memberId = 0;                // 0 = walk-in customer
    std::string memberNo, memberName, customerType;
    long long totalCents = 0, receivedCents = 0, changeCents = 0;
    std::string status, notes, voidReason, voidedByName, voidedAt, createdAt;
    long long itemCount = 0;  // units on the sale, filled for list views
    std::vector<SaleItem> items;
};

Json toJson(const ServiceItem& s);
Json toJson(const RentalAsset& a);
Json toJson(const MemberEquipment& e);
Json toJson(const Rental& r);
Json toJson(const StaffReport& r);  // never includes the stored file name
Json toJson(const User& u);
Json toJson(const Subcategory& s);
Json toJson(const Category& c);
Json toJson(const Supplier& s);
// fullDetails = email, notes and spending totals, only for people who manage members
enum class CustomerView { Summary, ManagerSummary, Profile };
Json toJson(const Member& m, CustomerView view);
Json toJson(const MemberProductUse& u);
Json toJson(const Product& p, bool includeCost);
Json toJson(const StockMovement& m);
Json toJson(const SaleItem& i);
Json toJson(const Sale& s, bool withItems);
