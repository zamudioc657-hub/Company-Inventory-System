#include "SalesService.h"

#include <algorithm>
#include <map>
#include <set>

#include "../core/Errors.h"
#include "../core/Util.h"
#include "../repositories/NotificationRepository.h"
#include "RentalService.h"
#include "Validation.h"

namespace {

bool methodOk(const std::string& m) {
    return m == "Cash" || m == "Card" || m == "E-Wallet" || m == "Online Banking" || m == "Other";
}

}  // namespace

CheckoutRequest SalesService::parseRequest(const Json& body) {
    CheckoutRequest req;
    req.requireFirearm = true;
    const Json& items = body.at("items");
    const Json& extras = body.at("extras");
    size_t productLines = items.isArray() ? items.size() : 0;
    size_t extraLines = extras.isArray() ? extras.size() : 0;
    if (productLines + extraLines == 0) throw badRequest("Add at least one product or service to the sale.");
    if (productLines + extraLines > 100) throw badRequest("Too many lines in one sale.");

    for (size_t i = 0; i < extraLines; ++i) {
        const Json& it = extras.at(i);
        SaleExtra x;
        x.type = it.at("type").str();
        x.refId = validate::whole(it, "id", "Item", 1, 2000000000LL);
        x.quantity = validate::whole(it, "quantity", "Quantity", 1, 1000, false, 1);
        x.dueAt = util::trim(it.at("due_at").str());
        req.extras.push_back(x);
    }

    for (size_t i = 0; i < productLines; ++i) {
        const Json& it = items.at(i);
        long long pid = validate::whole(it, "product_id", "Product", 1, 2000000000LL);
        long long qty = validate::whole(it, "quantity", "Quantity", 1, 100000);
        req.lines.emplace_back(pid, qty);
    }
    req.paymentMethod = body.at("payment_method").str("Cash");
    req.paymentTerms = body.at("payment_terms").str("full");
    req.notes = validate::text(body, "notes", "Notes", 255, false);
    req.memberId = validate::whole(body, "member_id", "Customer", 1, 2000000000LL, false, 0);
    if (req.memberId <= 0) throw badRequest("Choose a member or a registered walk-in customer.");
    req.transactionType = body.at("transaction_type").str();

    const Json& rec = body.at("amount_received");
    if (!rec.isNull() && !(rec.isString() && util::trim(rec.str()).empty()))
        req.receivedCents = validate::money(body, "amount_received", "Amount received");
    return req;
}

Sale SalesService::checkout(const AuthUser& actor, const CheckoutRequest& req) {
    if (!methodOk(req.paymentMethod)) throw badRequest("Choose a payment method.");
    if (req.paymentTerms != "full" && req.paymentTerms != "partial" && req.paymentTerms != "unpaid")
        throw badRequest("Choose full payment, partial payment or pay later.");
    if (req.paymentTerms != "full" && (req.memberId <= 0 || sales_.customerType(req.memberId) != "member"))
        throw badRequest("Only members may leave a balance.");
    if (req.lines.empty() && req.extras.empty()) throw badRequest("Add at least one product or service to the sale.");

    std::string type = "service";
    for (const auto& x : req.extras)
        if (x.type == "rental") type = "rental";
    if (!req.lines.empty()) type = "sale";
    if (!req.transactionType.empty() && req.transactionType != type)
        throw badRequest("The transaction type does not match the items.");
    if (req.memberId > 0) {
        std::string status = sales_.memberStatus(req.memberId);
        if (status.empty()) throw badRequest("The selected member does not exist.");
        if (status != "active") throw badRequest("The selected member is inactive.");
    }

    // merge duplicate lines so the stock check sees the real total per product
    std::map<long long, long long> wanted;
    std::vector<long long> order;
    for (const auto& line : req.lines) {
        if (line.second <= 0) throw badRequest("Quantities must be greater than zero.");
        if (!wanted.count(line.first)) order.push_back(line.first);
        wanted[line.first] += line.second;
    }

    std::string now = util::nowTimestamp();
    std::string day = now.substr(0, 10);
    std::string dayKey;
    for (char c : day)
        if (c != '-') dayKey += c;

    DbTransaction tx(db_);

    Sale sale;
    sale.userId = actor.id;
    sale.paymentMethod = req.paymentMethod;
    sale.status = "completed";
    sale.notes = req.notes;
    sale.memberId = req.memberId;
    sale.transactionType = type;

    for (long long pid : order) {
        auto product = products_.findById(pid);
        if (!product) throw badRequest("A product in this sale no longer exists.");
        if (product->status != "active") throw badRequest(product->name + " is archived and cannot be sold.");
        long long qty = wanted[pid];
        if (qty > product->quantity)
            throw badRequest("Not enough stock for " + product->name + ": " + std::to_string(product->quantity) +
                             " available, " + std::to_string(qty) + " requested.");

        SaleItem item;
        item.productId = pid;
        item.sku = product->sku;
        item.name = product->name;
        item.quantity = qty;
        item.unitCents = product->sellingCents;
        item.subtotalCents = product->sellingCents * qty;
        sale.totalCents += item.subtotalCents;
        sale.items.push_back(item);
    }
    addExtras(sale, req.extras, now);
    if (req.requireFirearm && !hasFirearm(sale.extras))
        throw badRequest("Choose a firearm first: rent one, or record the customer's own firearm.");

    if (req.paymentTerms == "partial") {
        if (req.receivedCents <= 0 || req.receivedCents >= sale.totalCents)
            throw badRequest("A partial payment must be more than 0 and less than the total (" +
                             util::money(sale.totalCents) + ").");
        sale.receivedCents = sale.paidCents = req.receivedCents;
        sale.paymentStatus = "partial";
    } else if (req.paymentTerms == "unpaid") {
        if (sale.totalCents <= 0) throw badRequest("There is nothing to pay on this transaction.");
        sale.paymentStatus = "unpaid";
    } else if (req.paymentMethod == "Cash" || req.receivedCents > 0) {
        if (req.receivedCents < sale.totalCents)
            throw badRequest("The amount received (" + util::money(req.receivedCents) + ") is less than the total (" +
                             util::money(sale.totalCents) + ").");
        sale.receivedCents = req.receivedCents;
        sale.changeCents = req.receivedCents - sale.totalCents;
    } else {
        sale.receivedCents = sale.totalCents;
        sale.changeCents = 0;
    }
    if (req.paymentTerms == "full") sale.paidCents = sale.totalCents;

    std::string txnPrefix = settings_.get("transaction_prefix", "TXN") + "-" + dayKey + "-";
    sale.transactionNo = txnPrefix + util::padLeft(sales_.countForPrefix(txnPrefix) + 1, 4);

    sale.id = sales_.insertSale(sale, now);
    for (const auto& item : sale.items) {
        sales_.insertItem(sale.id, item);
        if (!products_.changeQuantity(item.productId, -item.quantity, now))
            throw conflict("Stock for " + item.name + " changed while saving the sale. Please try again.");
        auto after = products_.findById(item.productId);
        if (after)
            NotificationRepository(db_).stockChanged(item.productId, item.name, after->quantity + item.quantity,
                                                     after->quantity, after->minStock);
        products_.addMovement(item.productId, actor.id, "sale", -item.quantity, after ? after->quantity : 0,
                              "Sale", sale.transactionNo, now);
    }

    for (const auto& x : sale.extras) {
        sales_.insertExtra(sale.id, x);
        if (x.type == "rental") rentals_.insertRental(x.refId, sale.id, sale.memberId, now, x.dueAt);
    }

    if (sale.paidCents > 0)
        sales_.insertPayment(sale.id, actor.id, "payment", sale.paymentMethod, sale.paidCents, now);

    std::string receiptNo = settings_.get("receipt_prefix", "RCP") + "-" + util::padLeft(sale.id, 6);
    sales_.insertReceipt(sale.id, receiptNo, now);
    tx.commit();

    return *sales_.findById(sale.id);
}

namespace {

// "2026-12-03T17:30" or "2026-12-03 17:30" -> "2026-12-03 17:30:00", "" if it is not a real date and time.
std::string parseDue(std::string s) {
    if (s.size() != 16 || (s[10] != 'T' && s[10] != ' ') || s[13] != ':') return "";
    for (int i : {11, 12, 14, 15})
        if (s[i] < '0' || s[i] > '9') return "";
    if (!util::isValidDate(s.substr(0, 10)) || s.substr(11, 2) > "23" || s.substr(14, 2) > "59") return "";
    s[10] = ' ';
    return s + ":00";
}

}  // namespace

// Names and prices always come from the database. Nothing here touches product stock.
void SalesService::addExtras(Sale& sale, const std::vector<SaleExtra>& wanted, const std::string& now) {
    std::set<std::pair<std::string, long long>> seen;
    for (SaleExtra x : wanted) {
        if (!seen.insert({x.type, x.refId}).second) throw badRequest("The same item was added twice.");
        if (x.quantity <= 0) throw badRequest("Quantities must be greater than zero.");

        if (x.type == "service") {
            auto s = rentals_.service(x.refId);
            if (!s || s->status != "active") throw badRequest("That service is not available.");
            x.name = s->name;
            x.unitCents = s->priceCents;
            x.dueAt.clear();
        } else if (x.type == "rental") {
            auto a = rentals_.asset(x.refId);
            if (!a || a->status != "active") throw badRequest("That equipment is not available for rent.");
            if (a->rented) throw conflict(a->name + " (" + a->code + "): every unit is rented out. Return one first.");
            if (sale.memberId <= 0) throw badRequest("Choose a customer before renting equipment.");
            x.dueAt = parseDue(x.dueAt);
            if (x.dueAt.empty()) throw badRequest("Enter the expected return date and time.");
            if (x.dueAt <= now) throw badRequest("The expected return must be later than now.");
            x.name = a->name + " (" + a->code + ")";
            x.unitCents = a->rateCents;
            x.quantity = 1;
        } else if (x.type == "member_owned") {
            auto e = rentals_.equipment(x.refId);
            if (!e || e->memberId != sale.memberId) throw badRequest("That equipment does not belong to the selected customer.");
            x.name = "Customer's own: " + e->description;
            x.unitCents = 0;  // never a company sale; any fee for it is a service line
            x.quantity = 1;
        } else {
            throw badRequest("Unknown item type.");
        }
        x.subtotalCents = x.unitCents * x.quantity;
        sale.totalCents += x.subtotalCents;
        sale.extras.push_back(x);
    }
}

bool SalesService::hasFirearm(const std::vector<SaleExtra>& extras) {
    for (const auto& x : extras) {
        if (x.type == "rental") {
            auto a = rentals_.asset(x.refId);
            if (a && RentalService::isFirearm(a->type)) return true;
        } else if (x.type == "member_owned") {
            auto e = rentals_.equipment(x.refId);
            if (e && RentalService::isFirearm(e->type)) return true;
        }
    }
    return false;
}

std::vector<Sale> SalesService::list(const AuthUser& actor, SaleFilter filter) {
    if (!actor.can("sales.view_all")) {
        if (!actor.can("sales.view_own")) throw forbidden("You do not have permission to view transactions.");
        filter.userId = actor.id;
    }
    return sales_.list(filter);
}

Sale SalesService::get(const AuthUser& actor, long long id) {
    auto s = sales_.findById(id);
    if (!s) throw notFound("Transaction not found.");
    if (!actor.can("sales.view_all")) {
        if (!actor.can("sales.view_own") || s->userId != actor.id) throw notFound("Transaction not found.");
    }
    return *s;
}

Sale SalesService::addPayment(const AuthUser& actor, long long id, const Json& body) {
    DbTransaction tx(db_);
    Sale sale = get(actor, id);  // same visibility rule as reading it
    if (sale.status != "completed") throw conflict("This transaction was voided.");
    long long balance = sale.totalCents - sale.paidCents;
    if (balance <= 0) throw conflict("This transaction is already fully paid.");

    std::string method = body.at("payment_method").str();
    if (!methodOk(method)) throw badRequest("Choose a payment method.");
    long long amount = validate::money(body, "amount", "Amount");
    if (amount <= 0 || amount > balance)
        throw badRequest("Enter an amount up to the balance of " + util::money(balance) + ".");

    sales_.insertPayment(id, actor.id, "payment", method, amount, util::nowTimestamp());
    sales_.setPaid(id, sale.paidCents + amount, sale.receivedCents + amount, amount == balance ? "paid" : "partial");
    tx.commit();
    return *sales_.findById(id);
}

Sale SalesService::voidSale(const AuthUser& actor, long long id, const std::string& reasonIn) {
    std::string reason = util::trim(reasonIn);
    if (reason.size() < 3) throw badRequest("Please enter the reason for voiding this transaction.");
    if (reason.size() > 255) throw badRequest("The reason is too long.");

    auto sale = sales_.findById(id);
    if (!sale) throw notFound("Transaction not found.");
    if (sale->status != "completed") throw conflict("This transaction was already voided.");

    std::string now = util::nowTimestamp();
    DbTransaction tx(db_);
    for (const auto& item : sale->items) {
        products_.changeQuantity(item.productId, item.quantity, now);
        auto after = products_.findById(item.productId);
        products_.addMovement(item.productId, actor.id, "void_return", item.quantity, after ? after->quantity : 0,
                              "Voided: " + reason, sale->transactionNo, now);
    }
    sales_.markVoided(id, actor.id, reason, now);
    rentals_.cancelForSale(id);
    NotificationRepository(db_).addForPermission("sales.void", actor.id, "void",
                                                 "Transaction " + sale->transactionNo + " was voided by " + actor.fullName,
                                                 "#/history?open=" + std::to_string(id));
    if (sale->paidCents > 0) {  // voiding gives back everything that was paid
        sales_.insertPayment(id, actor.id, "refund", sale->paymentMethod, sale->paidCents, now);
        sales_.setPaid(id, 0, sale->receivedCents, "refunded");
    }
    tx.commit();
    return *sales_.findById(id);
}

Json SalesService::companyInfo() {
    auto s = settings_.all();
    Json j = Json::object();
    for (const char* key : {"company_name", "company_address", "company_phone", "company_email", "company_website",
                            "tax_id", "currency_symbol", "receipt_footer", "company_logo"})
        j[key] = s.count(key) ? s[key] : "";
    return j;
}
