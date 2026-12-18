#include "Models.h"

#include "../core/Util.h"

std::string Product::stockStatus() const {
    if (quantity <= 0) return "out_of_stock";
    if (quantity <= minStock) return "low_stock";
    return "in_stock";
}

Json toJson(const User& u) {
    Json j = Json::object();
    j["id"] = u.id;
    j["username"] = u.username;
    j["full_name"] = u.fullName;
    j["email"] = u.email;
    j["phone"] = u.phone;
    j["photo"] = u.photo;
    j["role_id"] = u.roleId;
    j["role"] = u.roleCode;
    j["role_name"] = u.roleName;
    j["status"] = u.status;
    j["created_at"] = u.createdAt;
    j["last_login"] = u.lastLogin;
    return j;
}

Json toJson(const Subcategory& s) {
    Json j = Json::object();
    j["id"] = s.id;
    j["category_id"] = s.categoryId;
    j["name"] = s.name;
    j["description"] = s.description;
    j["created_at"] = s.createdAt;
    j["product_count"] = s.productCount;
    return j;
}

Json toJson(const Category& c) {
    Json j = Json::object();
    j["id"] = c.id;
    j["name"] = c.name;
    j["description"] = c.description;
    j["inventory_type"] = c.inventoryType;
    j["image"] = c.image;
    j["created_at"] = c.createdAt;
    j["product_count"] = c.productCount;
    Json subs = Json::array();
    for (const auto& s : c.subcategories) subs.push(toJson(s));
    j["subcategories"] = subs;
    return j;
}

Json toJson(const Supplier& s) {
    Json j = Json::object();
    j["id"] = s.id;
    j["name"] = s.name;
    j["contact_person"] = s.contactPerson;
    j["phone"] = s.phone;
    j["email"] = s.email;
    j["address"] = s.address;
    j["status"] = s.status;
    j["registered_at"] = s.registeredAt;
    j["photo"] = s.photo;
    j["product_count"] = s.productCount;
    return j;
}

Json toJson(const ServiceItem& s) {
    Json j = Json::object();
    j["id"] = s.id;
    j["name"] = s.name;
    j["price"] = util::fromCents(s.priceCents);
    j["status"] = s.status;
    return j;
}

Json toJson(const RentalAsset& a) {
    Json j = Json::object();
    j["id"] = a.id;
    j["asset_code"] = a.code;
    j["equipment_type"] = a.type;
    j["caliber"] = a.caliber;
    j["name"] = a.name;
    j["rate"] = util::fromCents(a.rateCents);
    j["status"] = a.status;
    j["rented"] = a.rented;
    j["units"] = a.units;
    j["available"] = a.units > a.rentedUnits ? a.units - a.rentedUnits : 0;
    return j;
}

Json toJson(const MemberEquipment& e) {
    Json j = Json::object();
    j["id"] = e.id;
    j["member_id"] = e.memberId;
    j["description"] = e.description;
    j["serial_no"] = e.serialNo;
    j["equipment_type"] = e.type;
    j["caliber"] = e.caliber;
    j["model"] = e.model;
    j["ltopf_expiry"] = e.ltopfExpiry;
    j["ltopf_control_no"] = e.ltopfControlNo;
    j["notes"] = e.notes;
    j["member_name"] = e.memberName;
    j["member_no"] = e.memberNo;
    j["created_at"] = e.createdAt;
    return j;
}

Json toJson(const Rental& r) {
    Json j = Json::object();
    j["id"] = r.id;
    j["asset_id"] = r.assetId;
    j["asset_code"] = r.assetCode;
    j["asset_name"] = r.assetName;
    j["member_id"] = r.memberId;
    j["member_name"] = r.memberName;
    j["transaction_no"] = r.transactionNo;
    j["started_at"] = r.startedAt;
    j["due_at"] = r.dueAt;
    j["returned_at"] = r.returnedAt;
    j["return_notes"] = r.returnNotes;
    j["released_by"] = r.releasedBy;
    j["returned_by"] = r.returnedBy;
    j["damaged"] = r.damaged;
    j["damage_notes"] = r.damageNotes;
    j["damage_cost"] = util::fromCents(r.damageCostCents);
    j["damage_status"] = r.damageStatus;
    j["status"] = r.status;
    j["overdue"] = r.status == "out" && r.dueAt < util::nowTimestamp();
    return j;
}

Json toJson(const StaffReport& r) {
    Json j = Json::object();
    j["id"] = r.id;
    j["staff"] = r.staffName;
    j["report_date"] = r.reportDate;
    j["file_type"] = r.fileType;
    j["file_size"] = r.fileSize;
    j["note"] = r.note;
    j["status"] = r.status;
    j["submitted_at"] = r.submittedAt;
    j["user_id"] = r.userId;
    j["reviewed_by"] = r.reviewerName;
    j["reviewed_at"] = r.reviewedAt;
    j["review_reason"] = r.reviewReason;
    j["replaces_id"] = r.replacesId;
    j["late_reason"] = r.lateReason;
    j["date_check"] = r.dateCheck;
    j["submitter_role"] = r.submitterRole;
    j["result_seen"] = r.resultSeen;
    return j;
}

Json toJson(const Member& m, CustomerView view) {
    Json j = Json::object();
    j["id"] = m.id;
    j["member_no"] = m.memberNo;
    j["full_name"] = m.fullName;
    j["phone"] = m.phone;
    j["photo"] = m.photo;
    j["status"] = m.status;
    j["joined_at"] = m.createdAt;
    j["customer_type"] = m.customerType;
    j["regular"] = m.regular();
    if (view == CustomerView::Profile) {
        j["id_type"] = m.idType;
        j["id_number"] = m.idNumber;
        j["ltap_no"] = m.ltapNo;
        j["lto_no"] = m.ltoNo;
        j["firearm_validity"] = m.firearmValidity;
        j["firearm_license_no"] = m.firearmLicenseNo;
        j["email"] = m.email;
        j["notes"] = m.notes;
    } else if (m.hasIdNumber || !m.idNumber.empty()) {
        j["id_masked"] = "****";
    }
    if (view != CustomerView::Summary) {
        j["transaction_count"] = m.transactionCount;
        j["total_spent"] = util::fromCents(m.spentCents);
    }
    return j;
}

Json toJson(const MemberProductUse& u) {
    Json j = Json::object();
    j["product_id"] = u.productId;
    j["sku"] = u.sku;
    j["name"] = u.name;
    j["quantity"] = u.quantity;
    j["times_bought"] = u.timesBought;
    j["total_spent"] = util::fromCents(u.spentCents);
    j["last_used"] = u.lastUsed;
    return j;
}

Json toJson(const Product& p, bool includeCost) {
    Json j = Json::object();
    j["id"] = p.id;
    j["sku"] = p.sku;
    j["name"] = p.name;
    j["category_id"] = p.categoryId;
    j["category"] = p.categoryName;
    j["inventory_type"] = p.inventoryType;
    if (p.subcategoryId > 0) j["subcategory_id"] = p.subcategoryId;
    else j["subcategory_id"] = nullptr;
    j["subcategory"] = p.subcategoryName;
    if (p.supplierId > 0) j["supplier_id"] = p.supplierId;
    else j["supplier_id"] = nullptr;
    j["supplier"] = p.supplierName;
    j["description"] = p.description;
    j["image"] = p.image;
    if (includeCost) j["purchase_price"] = util::fromCents(p.purchaseCents);
    j["selling_price"] = util::fromCents(p.sellingCents);
    j["quantity"] = p.quantity;
    j["min_stock"] = p.minStock;
    j["unit"] = p.unit;
    j["status"] = p.status;
    j["stock_status"] = p.stockStatus();
    j["created_at"] = p.createdAt;
    j["updated_at"] = p.updatedAt;
    return j;
}

Json toJson(const StockMovement& m) {
    Json j = Json::object();
    j["id"] = m.id;
    j["product_id"] = m.productId;
    j["product_name"] = m.productName;
    j["sku"] = m.productSku;
    j["user"] = m.userName;
    j["type"] = m.type;
    j["change"] = m.change;
    j["after"] = m.after;
    j["reason"] = m.reason;
    j["reference"] = m.reference;
    j["created_at"] = m.createdAt;
    return j;
}

Json toJson(const SaleItem& i) {
    Json j = Json::object();
    j["product_id"] = i.productId;
    j["sku"] = i.sku;
    j["name"] = i.name;
    j["quantity"] = i.quantity;
    j["unit_price"] = util::fromCents(i.unitCents);
    j["subtotal"] = util::fromCents(i.subtotalCents);
    return j;
}

Json toJson(const Sale& s, bool withItems) {
    Json j = Json::object();
    j["id"] = s.id;
    j["transaction_no"] = s.transactionNo;
    j["receipt_no"] = s.receiptNo;
    j["staff"] = s.staffName;
    j["user_id"] = s.userId;
    j["payment_method"] = s.paymentMethod;
    j["payment_status"] = s.paymentStatus;
    j["amount_paid"] = util::fromCents(s.paidCents);
    // a voided sale is owed nothing
    j["balance"] = util::fromCents(s.status == "completed" ? s.totalCents - s.paidCents : 0);
    j["transaction_type"] = s.transactionType;
    if (s.memberId > 0) j["member_id"] = s.memberId;
    else j["member_id"] = Json();
    j["member_no"] = s.memberNo;
    j["member_name"] = s.memberName;
    j["customer_type"] = s.customerType;
    j["total"] = util::fromCents(s.totalCents);
    j["amount_received"] = util::fromCents(s.receivedCents);
    j["change"] = util::fromCents(s.changeCents);
    j["status"] = s.status;
    j["notes"] = s.notes;
    j["void_reason"] = s.voidReason;
    j["voided_by"] = s.voidedByName;
    j["voided_at"] = s.voidedAt;
    j["created_at"] = s.createdAt;
    j["item_count"] = s.itemCount;
    if (withItems) {
        Json items = Json::array();
        for (const auto& it : s.items) items.push(toJson(it));
        j["items"] = items;
        Json extras = Json::array();
        for (const auto& x : s.extras) {
            Json e = Json::object();
            e["type"] = x.type;
            e["name"] = x.name;
            e["quantity"] = x.quantity;
            e["unit_price"] = util::fromCents(x.unitCents);
            e["subtotal"] = util::fromCents(x.subtotalCents);
            extras.push(e);
        }
        j["extras"] = extras;
        Json payments = Json::array();
        for (const auto& p : s.payments) {
            Json e = Json::object();
            e["kind"] = p.kind;
            e["method"] = p.method;
            e["amount"] = util::fromCents(p.amountCents);
            e["staff"] = p.staffName;
            e["created_at"] = p.createdAt;
            payments.push(e);
        }
        j["payments"] = payments;
    }
    return j;
}
