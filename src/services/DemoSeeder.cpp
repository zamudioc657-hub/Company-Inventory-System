#include "DemoSeeder.h"

#include <algorithm>
#include <map>
#include <random>

#include "../core/Crypto.h"
#include "../core/Util.h"
#include "../repositories/CatalogRepository.h"
#include "../repositories/ProductRepository.h"
#include "../repositories/SaleRepository.h"
#include "../repositories/SettingsRepository.h"
#include "../repositories/UserRepository.h"
#include "InventoryService.h"
#include "SalesService.h"

namespace demo {

namespace {

const int kHistoryDays = 75;

struct DemoProduct {
    const char* sku;
    const char* name;
    int category;
    int supplier;
    long long costCents, priceCents;
    int minStock;
    const char* unit;
    const char* description;
    int finalStock;  // stock we want to see once the whole history has been replayed
    int weight;      // how often it shows up in sales
    int endDelta;    // restock (+) or count correction (-) booked at the end of the history
};

const char* kCategories[][2] = {
    {"Handgun Ammunition", "Pistol cartridges for range use"},
    {"Rifle Ammunition", "Rifle cartridges for range use"},
    {"Shotgun Ammunition", "Shotshells for the range"},
    {"Targets", "Paper, adhesive and steel targets"},
    {"Hearing Protection", "Earmuffs and earplugs"},
    {"Eye Protection", "Shooting glasses"},
    {"Cleaning & Maintenance", "Cleaning kits, oil and patches"},
    {"Cases & Storage", "Cases, bags and pouches"},
    {"Range Accessories", "Loaders, mats and merchandise"},
};

struct DemoSupplier {
    const char *name, *contact, *phone, *email, *address, *status;
};

const DemoSupplier kSuppliers[] = {
    {"Sierra Vista Ammo Wholesale (DEMO)", "Daniel Ortega", "555-0101", "orders@sierravista-demo.example",
     "100 Sample Industrial Blvd, Demo City", "active"},
    {"Chihuahuan Range Supply Co. (DEMO)", "Patricia Lim", "555-0102", "sales@chihuahuan-demo.example",
     "22 Placeholder Road, Demo City", "active"},
    {"Lone Star Safety Gear (DEMO)", "Marcus Webb", "555-0103", "hello@lonestar-demo.example",
     "8 Example Plaza, Demo City", "active"},
    {"Mesa Cleaning Products (DEMO)", "Sofia Delgado", "555-0104", "info@mesa-demo.example",
     "45 Fictional Ave, Demo City", "active"},
    {"Franklin Mountain Outfitters (DEMO)", "Tom Hargrove", "555-0105", "contact@franklin-demo.example",
     "9 Test Street, Demo City", "inactive"},
};

const DemoProduct kProducts[] = {
    {"AMM-9MM-115", "9mm FMJ 115gr (50 rds)", 0, 0, 1150, 1799, 40, "box", "Full metal jacket target ammunition", 180, 18, 0},
    {"AMM-9MM-124", "9mm FMJ 124gr (50 rds)", 0, 0, 1200, 1899, 40, "box", "Full metal jacket target ammunition", 95, 12, 0},
    {"AMM-45-230", ".45 ACP FMJ 230gr (50 rds)", 0, 0, 1850, 2799, 30, "box", "Full metal jacket target ammunition", 62, 8, 0},
    {"AMM-380-95", ".380 ACP FMJ 95gr (50 rds)", 0, 0, 1500, 2399, 25, "box", "Full metal jacket target ammunition", 12, 4, 0},
    {"AMM-40-180", ".40 S&W FMJ 180gr (50 rds)", 0, 0, 1550, 2499, 25, "box", "Full metal jacket target ammunition", 0, 3, 0},
    {"AMM-22LR-40", ".22 LR 40gr (100 rds)", 0, 0, 650, 1099, 50, "box", "Rimfire plinking ammunition", 240, 14, 60},
    {"AMM-556-55", "5.56x45mm FMJ 55gr (20 rds)", 1, 0, 900, 1499, 40, "box", "Full metal jacket target ammunition", 150, 10, 0},
    {"AMM-223-55", ".223 Rem FMJ 55gr (20 rds)", 1, 0, 950, 1599, 30, "box", "Full metal jacket target ammunition", 70, 5, 0},
    {"AMM-308-147", ".308 Win FMJ 147gr (20 rds)", 1, 0, 1500, 2399, 25, "box", "Full metal jacket target ammunition", 22, 4, 0},
    {"AMM-762-123", "7.62x39mm FMJ 123gr (20 rds)", 1, 0, 800, 1399, 30, "box", "Full metal jacket target ammunition", 88, 5, 0},
    {"AMM-12G-TGT", "12 Gauge Target Load 2-3/4in (25 rds)", 2, 1, 550, 899, 40, "box", "Light target load", 130, 7, 0},
    {"AMM-12G-BRD", "12 Gauge Birdshot #7.5 (25 rds)", 2, 1, 600, 949, 30, "box", "Field and clay load", 9, 3, 0},
    {"TGT-PAP-SIL", "Paper Target Silhouette (pack of 25)", 3, 1, 600, 1199, 15, "pack", "Standard silhouette paper targets", 48, 8, 0},
    {"TGT-PAP-BUL", "Paper Target Bullseye 8in (pack of 50)", 3, 1, 700, 1399, 15, "pack", "Bullseye paper targets", 36, 6, 0},
    {"TGT-SPL-12", "Splatter Target Stickers (pack of 12)", 3, 1, 350, 699, 20, "pack", "Adhesive impact-reveal stickers", 55, 4, 0},
    {"TGT-STL-8", "Steel Gong Target 8in", 3, 1, 3800, 6499, 3, "pc", "AR500 steel gong with chain", 7, 1, 0},
    {"HRG-MUF-25", "Passive Earmuffs NRR 25", 4, 2, 900, 1699, 10, "pc", "Folding passive earmuffs", 26, 5, 0},
    {"HRG-ELE-01", "Electronic Earmuffs", 4, 2, 3200, 5499, 5, "pc", "Sound-amplifying electronic earmuffs", 3, 2, 0},
    {"HRG-PLG-10", "Foam Earplugs (10 pairs)", 4, 2, 250, 599, 20, "pack", "Disposable foam earplugs", 90, 9, 0},
    {"EYE-CLR-01", "Shooting Glasses - Clear", 5, 2, 600, 1299, 12, "pc", "Impact-rated clear lenses", 33, 6, 0},
    {"EYE-AMB-01", "Shooting Glasses - Amber", 5, 2, 600, 1299, 12, "pc", "Impact-rated amber lenses", 0, 3, 0},
    {"CLN-KIT-UNI", "Universal Cleaning Kit", 6, 3, 1400, 2499, 8, "set", "Rods, brushes and jags in a case", 18, 3, 0},
    {"CLN-OIL-4", "Gun Oil 4 oz", 6, 3, 450, 899, 10, "bottle", "Lubricant and protectant", 25, 3, 0},
    {"CLN-PCH-200", "Cleaning Patches (200 ct)", 6, 3, 300, 649, 15, "pack", "Cotton cleaning patches", 41, 3, 0},
    {"CSE-PST-SFT", "Soft Pistol Case", 7, 4, 1200, 2299, 6, "pc", "Padded soft case", 14, 2, 0},
    {"CSE-BAG-LRG", "Range Bag - Large", 7, 4, 2600, 4499, 4, "pc", "Large padded range bag", 9, 2, 0},
    {"CSE-MAG-DBL", "Double Magazine Pouch", 7, 4, 800, 1599, 8, "pc", "Belt-mounted double pouch", 5, 2, 0},
    {"ACC-LDR-PST", "Universal Pistol Magazine Loader", 8, 4, 700, 1399, 8, "pc", "Speed loader for pistol magazines", 20, 3, 0},
    {"ACC-MAT-RNG", "Shooting Range Mat", 8, 4, 1800, 3199, 4, "pc", "Padded shooting mat", 11, 2, -1},
    {"ACC-CAP-LOGO", "Range Cap (DEMO merchandise)", 8, 4, 900, 1999, 10, "pc", "Sample merchandise item", 30, 3, 0},
};

const int kProductCount = static_cast<int>(sizeof(kProducts) / sizeof(kProducts[0]));

struct DemoUser {
    const char *username, *fullName, *email, *password, *role;
};

const DemoUser kUsers[] = {
    {"superadmin", "Demo Super Admin", "superadmin@demo.example", "Super@123", "super_admin"},
    {"admin", "Demo Admin", "admin@demo.example", "Admin@123", "admin"},
    {"staff1", "Alex Rivera", "alex@demo.example", "Staff@123", "staff"},
    {"staff2", "Jamie Cruz", "jamie@demo.example", "Staff@123", "staff"},
};

struct PlannedSale {
    std::string timestamp;
    int staff;  // index into the staff list below
    std::vector<std::pair<int, int>> lines;  // product index, quantity
    std::string method;
    bool voided = false;
};

AuthUser authFor(long long id) {
    AuthUser a;
    a.id = id;
    return a;
}

std::string pickMethod(std::mt19937& rng) {
    int r = static_cast<int>(rng() % 100);
    if (r < 50) return "Cash";
    if (r < 96) return "Card";
    return "Other";
}

}  // namespace

bool databaseIsEmpty(Database& db) { return db.scalarInt("SELECT COUNT(*) AS v FROM users") == 0; }

void seed(Database& db) {
    UserRepository users(db);
    CatalogRepository catalog(db);
    ProductRepository products(db);
    SaleRepository sales(db);
    SettingsRepository settings(db);
    InventoryService inventory(db, products, catalog);
    SalesService salesService(db, products, sales, settings);

    std::string today = util::today();
    std::string start = util::addDays(today, -kHistoryDays);

    // ---- users ----
    std::map<std::string, long long> userIds;
    {
        util::ClockOverride clock(util::addDays(today, -kHistoryDays - 2) + " 08:00:00");
        for (const auto& du : kUsers) {
            User u;
            u.username = du.username;
            u.fullName = du.fullName;
            u.email = du.email;
            u.passwordHash = crypto::hashPassword(du.password);
            u.roleId = users.roleByCode(du.role)->id;
            u.status = "active";
            userIds[du.username] = users.insert(u, util::nowTimestamp());
        }
    }
    AuthUser owner = authFor(userIds["superadmin"]);
    std::vector<long long> cashiers = {userIds["staff1"], userIds["staff2"], userIds["admin"]};
    const int cashierWeights[] = {45, 40, 15};

    // ---- categories and suppliers ----
    std::vector<long long> categoryIds, supplierIds;
    {
        util::ClockOverride clock(util::addDays(today, -kHistoryDays - 1) + " 08:30:00");
        for (const auto& c : kCategories) {
            Category cat;
            cat.name = c[0];
            cat.description = c[1];
            categoryIds.push_back(catalog.insertCategory(cat, util::nowTimestamp()));
        }
        for (const auto& s : kSuppliers) {
            Supplier sup;
            sup.name = s.name;
            sup.contactPerson = s.contact;
            sup.phone = s.phone;
            sup.email = s.email;
            sup.address = s.address;
            sup.status = s.status;
            supplierIds.push_back(catalog.insertSupplier(sup, util::nowTimestamp()));
        }
    }

    // ---- plan the sales history first, so opening stock can be worked out ----
    std::mt19937 rng(20260);
    std::vector<int> weightTable;
    for (int i = 0; i < kProductCount; ++i)
        for (int w = 0; w < kProducts[i].weight; ++w) weightTable.push_back(i);

    std::string nowTs = util::nowTimestamp();
    int nowHour = std::atoi(nowTs.substr(11, 2).c_str());
    int nowMin = std::atoi(nowTs.substr(14, 2).c_str());

    std::vector<PlannedSale> plan;
    for (std::string day = start; day <= today; day = util::addDays(day, 1)) {
        int weekday = util::daysBetween(util::weekStart(day), day);  // Monday = 0
        int count = 3 + static_cast<int>(rng() % 4) + (weekday >= 5 ? 4 : 0);
        bool isToday = day == today;
        if (isToday) count /= 2;

        for (int n = 0; n < count; ++n) {
            int hour = 9 + static_cast<int>(rng() % 11);
            int minute = static_cast<int>(rng() % 60);
            if (isToday) {
                if (nowHour < 10) break;
                hour = 9 + static_cast<int>(rng() % static_cast<unsigned>(std::max(1, nowHour - 9)));
                if (hour >= nowHour) hour = nowHour - 1;
            }
            (void)nowMin;

            PlannedSale ps;
            char buf[24];
            std::snprintf(buf, sizeof buf, " %02d:%02d:%02d", hour, minute, static_cast<int>(rng() % 60));
            ps.timestamp = day + buf;

            int r = static_cast<int>(rng() % 100);
            int pick = 0, acc = 0;
            for (int i = 0; i < 3; ++i) {
                acc += cashierWeights[i];
                if (r < acc) { pick = i; break; }
            }
            ps.staff = pick;
            ps.method = pickMethod(rng);

            int lines = 1 + static_cast<int>(rng() % 3);
            for (int l = 0; l < lines; ++l) {
                int p = weightTable[rng() % weightTable.size()];
                bool ammo = kProducts[p].category <= 2;
                int qty = ammo ? 1 + static_cast<int>(rng() % 4) : 1 + static_cast<int>(rng() % 2);
                ps.lines.emplace_back(p, qty);
            }
            plan.push_back(ps);
        }
    }
    std::sort(plan.begin(), plan.end(), [](const PlannedSale& a, const PlannedSale& b) { return a.timestamp < b.timestamp; });

    // a few returns that get voided later on
    int voidedCount = 0;
    for (size_t i = 40; i < plan.size() && voidedCount < 4; i += 97) {
        if (plan[i].timestamp.substr(0, 10) == today) continue;
        bool safe = true;
        for (const auto& line : plan[i].lines)
            if (kProducts[line.first].finalStock < 30) safe = false;
        if (!safe) continue;
        plan[i].voided = true;
        ++voidedCount;
    }

    std::vector<long long> netSold(kProductCount, 0);
    for (const auto& ps : plan)
        if (!ps.voided)
            for (const auto& line : ps.lines) netSold[line.first] += line.second;

    // ---- products (opening stock = what must be on hand so the history ends at finalStock) ----
    std::vector<long long> productIds(kProductCount, 0);
    {
        util::ClockOverride clock(start + " 07:45:00");
        for (int i = 0; i < kProductCount; ++i) {
            const DemoProduct& dp = kProducts[i];
            Json body = Json::object();
            body["name"] = dp.name;
            body["sku"] = dp.sku;
            body["category_id"] = categoryIds[dp.category];
            body["supplier_id"] = supplierIds[dp.supplier];
            body["description"] = dp.description;
            body["purchase_price"] = util::fromCents(dp.costCents);
            body["selling_price"] = util::fromCents(dp.priceCents);
            body["min_stock"] = dp.minStock;
            body["unit"] = dp.unit;
            body["quantity"] = static_cast<long long>(dp.finalStock) - dp.endDelta + netSold[i];
            productIds[i] = inventory.create(owner, body).id;
        }
    }

    // ---- replay the sales ----
    for (const auto& ps : plan) {
        CheckoutRequest req;
        for (const auto& line : ps.lines) req.lines.emplace_back(productIds[line.first], line.second);
        req.paymentMethod = ps.method;

        long long total = 0;
        for (const auto& line : ps.lines) total += kProducts[line.first].priceCents * line.second;
        req.receivedCents = ((total + 499) / 500) * 500;
        if (req.receivedCents == total && rng() % 2) req.receivedCents += 500;

        util::ClockOverride clock(ps.timestamp);
        Sale sale = salesService.checkout(authFor(cashiers[ps.staff]), req);

        if (ps.voided) {
            util::ClockOverride voidClock(ps.timestamp.substr(0, 10) + " 20:30:00");
            salesService.voidSale(authFor(userIds["admin"]), sale.id, "Customer returned the items (demo)");
        }
    }

    // ---- end of history: deliveries and count corrections ----
    {
        util::ClockOverride clock(util::addDays(today, -2) + " 16:00:00");
        for (int i = 0; i < kProductCount; ++i) {
            if (kProducts[i].endDelta == 0) continue;
            Json body = Json::object();
            body["mode"] = kProducts[i].endDelta > 0 ? "add" : "remove";
            body["quantity"] = std::abs(kProducts[i].endDelta);
            body["reason"] = kProducts[i].endDelta > 0 ? "Delivery received from supplier" : "Count correction (damaged item)";
            inventory.adjustStock(authFor(userIds["admin"]), productIds[i], body);
        }
    }

    // ---- make sure the final stock is exactly what the demo promises ----
    for (int i = 0; i < kProductCount; ++i) {
        auto p = products.findById(productIds[i]);
        if (p && p->quantity != kProducts[i].finalStock) {
            Json body = Json::object();
            body["mode"] = "set";
            body["quantity"] = kProducts[i].finalStock;
            body["reason"] = "Physical count";
            inventory.adjustStock(authFor(userIds["admin"]), productIds[i], body);
        }
    }

    settings.set("demo_data", "true", util::nowTimestamp());
}

}  // namespace demo
