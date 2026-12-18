#include <cstdlib>
#include <mutex>
#include "http/SessionStore.h"
#include "controllers/ApiContext.h"
#include <filesystem>
#include <iostream>
#include <memory>

#include "config/AppConfig.h"
#include "core/Crypto.h"
#include "core/Errors.h"
#include "core/Json.h"
#include "core/Util.h"
#include "db/DatabaseFactory.h"
#include "db/Migrator.h"
#include "db/SqliteDatabase.h"
#include "repositories/CatalogRepository.h"
#include "repositories/ProductRepository.h"
#include "repositories/RecycleBin.h"
#include "repositories/ReportRepository.h"
#include "repositories/SaleRepository.h"
#include "repositories/SettingsRepository.h"
#include "repositories/UserRepository.h"
#include "services/AuthService.h"
#include "services/CredentialService.h"
#include "services/CatalogService.h"
#include "services/DemoSeeder.h"
#include "services/ExportService.h"
#include "repositories/MemberRepository.h"
#include "services/InventoryService.h"
#include "repositories/ActivityRepository.h"
#include "repositories/NotificationRepository.h"
#include "services/ChatService.h"
#include "services/DailyReportService.h"
#include "services/MemberService.h"
#include "services/StaffReportService.h"
#include "services/RentalService.h"
#include "services/UploadService.h"
#include "services/ReportService.h"
#include "services/SalesService.h"
#include "services/UserService.h"

static int g_failed = 0;
static int g_checks = 0;

#define CHECK(cond)                                                               \
    do {                                                                          \
        ++g_checks;                                                               \
        if (!(cond)) {                                                            \
            ++g_failed;                                                           \
            std::cout << "  FAIL  " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
        }                                                                         \
    } while (0)

#define CHECK_THROWS(expr, expectedStatus)                                        \
    do {                                                                          \
        ++g_checks;                                                               \
        bool threw = false;                                                       \
        try { expr; } catch (const AppError& e) { threw = e.status() == (expectedStatus); } \
        catch (...) {}                                                            \
        if (!threw) {                                                             \
            ++g_failed;                                                           \
            std::cout << "  FAIL  " << __FILE__ << ":" << __LINE__ << "  expected AppError " #expectedStatus " from " #expr "\n"; \
        }                                                                         \
    } while (0)

static void testCrypto() {
    std::cout << "crypto\n";
    CHECK(crypto::toHex(crypto::sha256("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(crypto::toHex(crypto::pbkdf2Sha256("password", "salt", 1, 32)) ==
          "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    CHECK(crypto::toHex(crypto::pbkdf2Sha256("password", "salt", 2, 32)) ==
          "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    std::string h = crypto::hashPassword("Secret#123");
    CHECK(crypto::verifyPassword("Secret#123", h));
    CHECK(!crypto::verifyPassword("secret#123", h));
    CHECK(h != crypto::hashPassword("Secret#123"));  // random salt
}

static void testJsonAndDates() {
    std::cout << "json / dates / csv\n";
    Json j = Json::parse(R"({"a":1,"b":[true,null,"x\né"],"c":{"d":2.5}})");
    CHECK(j.at("a").integer() == 1);
    CHECK(j.at("b").at(2).str() == "x\n\xC3\xA9");
    CHECK(j.at("c").at("d").number() == 2.5);
    CHECK(Json::parse(j.dump()).dump() == j.dump());
    bool bad = false;
    try { Json::parse("{\"a\":"); } catch (const JsonError&) { bad = true; }
    CHECK(bad);

    CHECK(util::weekStart("2026-11-24") == "2026-11-23");
    CHECK(util::weekStart("2026-11-22") == "2026-11-16");
    CHECK(util::addDays("2026-12-31", 1) == "2027-01-01");
    CHECK(util::addDays("2028-03-01", -1) == "2028-02-29");
    CHECK(util::addMonths("2026-11-24", -11) == "2025-12-01");
    CHECK(util::daysBetween("2026-11-01", "2026-11-24") == 23);
    CHECK(!util::isValidDate("2026-02-30"));
    CHECK(util::money(1999) == "19.99");
    CHECK(util::money(5) == "0.05");
    CHECK(util::csvText("=SUM(A1)") == "'=SUM(A1)");
    CHECK(util::csvText("a,b") == "\"a,b\"");
}

struct Fixture {
    AppConfig config = AppConfig::load(".");
    std::unique_ptr<Database> db;
    std::unique_ptr<UserRepository> users;
    std::unique_ptr<CatalogRepository> catalog;
    std::unique_ptr<ProductRepository> products;
    std::unique_ptr<SaleRepository> sales;
    std::unique_ptr<SettingsRepository> settings;
    std::unique_ptr<ReportRepository> reportData;
    std::unique_ptr<InventoryService> inventory;
    std::unique_ptr<SalesService> salesService;
    std::unique_ptr<UserService> userService;
    std::unique_ptr<AuthService> auth;

    Fixture() {
        db = std::make_unique<SqliteDatabase>(":memory:");
        dbfactory::installSqliteSchema(*db, config);
        migrator::migrate(*db, config);
        demo::seed(*db);
        users = std::make_unique<UserRepository>(*db);
        catalog = std::make_unique<CatalogRepository>(*db);
        products = std::make_unique<ProductRepository>(*db);
        sales = std::make_unique<SaleRepository>(*db);
        settings = std::make_unique<SettingsRepository>(*db);
        reportData = std::make_unique<ReportRepository>(*db);
        inventory = std::make_unique<InventoryService>(*db, *products, *catalog);
        salesService = std::make_unique<SalesService>(*db, *products, *sales, *settings);
        userService = std::make_unique<UserService>(*users);
        auth = std::make_unique<AuthService>(*users);
    }
};

static void testSeedConsistency(Fixture& f) {
    std::cout << "demo data consistency\n";
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM users") == 4);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM products") == 30);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales") > 200);

    // stock on hand must equal the sum of all its movements, and the last "after" value
    auto rows = f.db->query("SELECT id, quantity FROM products");
    bool allMatch = true;
    for (const auto& r : rows) {
        long long id = r.i64("id");
        long long sum = f.db->scalarInt("SELECT COALESCE(SUM(quantity_change),0) AS v FROM inventory_movements WHERE product_id = ?", {id});
        long long last = f.db->scalarInt("SELECT quantity_after AS v FROM inventory_movements WHERE product_id = ? ORDER BY id DESC LIMIT 1", {id});
        if (sum != r.i64("quantity") || last != r.i64("quantity")) allMatch = false;
    }
    CHECK(allMatch);

    // every sale total equals the sum of its lines, and line subtotals are qty * price
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales s WHERE ABS(s.total_amount - (SELECT SUM(subtotal) FROM sale_items i WHERE i.sale_id = s.id)) > 0.001") == 0);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sale_items WHERE ABS(subtotal - quantity * unit_price) > 0.001") == 0);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales WHERE status = 'voided'") >= 1);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM receipts") == f.db->scalarInt("SELECT COUNT(*) AS v FROM sales"));
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM products WHERE quantity <= 0") >= 1);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM products WHERE quantity > 0 AND quantity <= min_stock") >= 3);
}

static AuthUser login(Fixture& f, const std::string& user, const std::string& pw) { return f.auth->login(user, pw); }

static void testPrivateImages() {
    namespace fs = std::filesystem;
    Fixture f;
    auto admin = f.db->scalarInt("SELECT id AS v FROM users WHERE username = 'admin'");
    auto staff = f.db->scalarInt("SELECT id AS v FROM users WHERE username = 'staff1'");
    f.db->execute("DELETE FROM role_permissions WHERE role_id = (SELECT role_id FROM users WHERE id = ?)", {staff});
    f.config.rootDir = (fs::temp_directory_path() / ("epfr-images-" + util::randomHex(10))).string();
    ApiContext ctx(f.config, *f.db);
    HttpRequest owner, other, guest;
    owner.method = other.method = guest.method = "GET";
    owner.cookies["epfr_sid"] = ctx.sessions.create(admin);
    other.cookies["epfr_sid"] = ctx.sessions.create(staff);
    auto read = [&](HttpRequest req, const std::string& path) {
        req.path = "/" + path;
        HttpResponse res;
        ctx.serveImage(req, res);
        return res;
    };
    owner.body = R"({"data":"R0lGODlhAQABAIAAAAAAAP///ywAAAAAAQABAAACAUwAOw=="})";
    auto logo = Json::parse(owner.body);
    auto path = ctx.uploadPreview(owner, "members");
    CHECK(read(owner, path).status == 200);
    CHECK(read(guest, path).status == 404 && read(other, path).status == 404);
    auto form = Json::parse(R"({"full_name":"Fictional Image Test","phone":"0917 000 0000","id_type":"Other","id_number":"TEST-82"})");
    form["photo"] = path;
    owner.body = form.dump();
    other.body = owner.body;
    CHECK_THROWS(ctx.imageBody(other, "members"), 403);
    CHECK_THROWS(ctx.imageBody(owner, "suppliers"), 403);
    auto m = ctx.memberService.create(admin, ctx.imageBody(owner, "members"));
    ctx.previews.clear();  // existing file after a restart
    CHECK(ctx.imageBody(owner, "members", m.id).at("photo").str() == path);
    CHECK_THROWS(ctx.imageBody(owner, "members"), 403);
    auto result = read(owner, path);
    CHECK(result.status == 200 && result.contentType == "image/gif" && result.body.substr(0, 6) == "GIF89a");
    CHECK(result.headers.front().second == "private, no-store");
    CHECK(read(other, path).status == 404);
    CHECK(read(guest, path).status == 404);
    guest.method = "HEAD";
    CHECK(read(guest, path).status == 404);
    CHECK(read(owner, "uploads/../config/database.ini").status == 404);
    CHECK(read(owner, path + ":stream").status == 404);
    CHECK(read(owner, "uploads/private.pdf").status == 404);
    ctx.settings.set("company_logo", path, util::nowTimestamp());
    CHECK(read(guest, path).status == 404);
    ctx.settingsService.updateLogo(logo);
    guest.method = "GET";
    CHECK(read(guest, ctx.settings.get("company_logo", "")).status == 200);
    ctx.sessions.destroy(sessionToken(owner));
    CHECK(read(owner, path).status == 404);
    std::error_code ignored;
    fs::remove_all(f.config.rootDir, ignored);
}

static void testAdminApi(Fixture& f, const AuthUser& staff) {
    ApiContext ctx(f.config, *f.db);
    Router router;
    registerAuthRoutes(router, ctx);
    registerUserRoutes(router, ctx);
    auto request = [&](HttpRequest req) {
        HttpResponse res;
        CHECK(router.dispatch(req, res));
        return res;
    };
    HttpRequest req;
    req.method = "GET";
    req.path = "/api/app-info";
    auto info = request(req);
    CHECK(info.status == 200 && Json::parse(info.body).at("database").str() == "SQLite");
    req.path = "/api/me";
    CHECK(request(req).status == 401);
    auto token = ctx.sessions.create(staff.id);
    req.cookies["epfr_sid"] = token;
    auto me = request(req);
    CHECK(me.status == 200 && me.body.find(token) == std::string::npos);
    CHECK(me.body.find(f.users->findById(staff.id).value().passwordHash) == std::string::npos);
    CHECK(me.body.find(f.db->description()) == std::string::npos);
    req.path = "/api/users";
    CHECK(request(req).status == 403);
    req.method = "POST";
    req.path = "/api/logout";
    CHECK(request(req).status == 403);
    req.headers["x-epfr"] = "0";
    CHECK(request(req).status == 403 && ctx.sessions.lookup(token));
    req.headers["x-epfr"] = "1";
    CHECK(request(req).status == 200 && !ctx.sessions.lookup(token));
}

static void testAuditProtection(Fixture& f, const AuthUser& root, const AuthUser& admin, const AuthUser& staff) {
    ApiContext ctx(f.config, *f.db);
    Router router;
    registerSettingsRoutes(router, ctx);
    registerUserRoutes(router, ctx);
    registerAuthRoutes(router, ctx);
    auto send = [&](long long actor, std::string method, std::string path, std::string body = "") {
        HttpRequest req;
        req.method = method;
        req.path = path;
        req.query = "probe=private";
        req.body = body;
        req.headers["x-epfr"] = "1";
        if (actor) req.cookies["epfr_sid"] = ctx.sessions.create(actor);
        HttpResponse res;
        CHECK(router.dispatch(req, res));
        return res;
    };
    auto count = [&]() { return f.db->scalarInt("SELECT COUNT(*) AS v FROM admin_audit"); };
    auto last = [&](long long actor, const std::string& action) {
        auto row = f.db->queryOne("SELECT * FROM admin_audit ORDER BY id DESC LIMIT 1");
        return row && row->i64("actor_id") == actor && row->str("action") == action && !row->str("recorded_at").empty();
    };
    CHECK(send(0, "GET", "/api/settings/audit").status == 401);
    CHECK(last(0, "DENIED 401 GET /api/settings/audit"));
    CHECK(send(staff.id, "PUT", "/api/settings/company", R"({"company_name":"private"})").status == 403);
    CHECK(last(staff.id, "DENIED 403 PUT /api/settings/company"));
    auto id = std::to_string(staff.roleId);
    auto path = "/api/roles/" + id + "/permissions";
    auto original = ctx.users.permissionsForRole(staff.roleId);
    Json codes = Json::array(), changed = Json::array();
    for (const auto& code : original) {
        codes.push(code);
        if (code != "inventory.view") changed.push(code);
    }
    auto save = [&](const Json& permissions) {
        Json body = Json::object();
        body["permissions"] = permissions;
        return send(admin.id, "PUT", path, body.dump());
    };
    const auto before = count();
    f.db->execute("CREATE TRIGGER reject_delta BEFORE INSERT ON admin_audit WHEN NEW.action LIKE 'ROLE %' "
                  "BEGIN SELECT RAISE(ABORT,'fictional failure'); END");
    CHECK(save(changed).status == 503);
    CHECK(count() == before && ctx.users.permissionsForRole(staff.roleId) == original);
    f.db->execute("DROP TRIGGER reject_delta");
    CHECK(save(changed).status == 200 && last(admin.id, "ROLE #" + id + " REVOKE inventory.view"));
    CHECK(save(codes).status == 200 && last(admin.id, "ROLE #" + id + " GRANT inventory.view"));
    CHECK(ctx.users.permissionsForRole(staff.roleId) == original);
    auto company = ctx.settings.get("company_name", "");
    f.db->execute("CREATE TRIGGER reject_audit BEFORE INSERT ON admin_audit BEGIN SELECT RAISE(IGNORE); END");
    auto failure = send(root.id, "PUT", "/api/settings/company", R"({"company_name":"private"})");
    CHECK(failure.status == 503 && failure.body.find("Audit log unavailable") != std::string::npos);
    CHECK(ctx.settings.get("company_name", "") == company);
    CHECK(send(admin.id, "POST", "/api/users",
               R"({"username":"audit_test","password":"TestOnly85","full_name":"Test Only","phone":"0917 000 0085"})").status == 503);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM users WHERE username='audit_test'") == 0);
    CHECK(send(staff.id, "GET", "/api/settings/audit").status == 403);
    f.db->execute("DROP TRIGGER reject_audit");
}

static void testAdminValidation(Fixture& f, const AuthUser& root, const AuthUser& staff) {
    ApiContext ctx(f.config, *f.db);
    Router router;
    registerUserRoutes(router, ctx);
    registerMemberRoutes(router, ctx);
    registerCatalogRoutes(router, ctx);
    registerChatRoutes(router, ctx);
    registerNotificationRoutes(router, ctx);
    auto token = ctx.sessions.create(root.id);
    auto send = [&](std::string method, std::string path, std::string body = "", std::string query = "") {
        HttpRequest req;
        req.method = method;
        req.path = path;
        req.query = query;
        req.body = body;
        req.headers["x-epfr"] = "1";
        req.cookies["epfr_sid"] = token;
        HttpResponse res;
        CHECK(router.dispatch(req, res));
        return res;
    };
    auto invalid = [](const HttpResponse& res) {
        CHECK(res.status == 400 && !Json::parse(res.body).at("error").str().empty());
        CHECK(res.body.find("private-probe") == std::string::npos);
    };
    auto path = "/api/roles/" + std::to_string(staff.roleId) + "/permissions";
    auto original = ctx.users.permissionsForRole(staff.roleId);
    for (auto body : {"", "{", "[]", "{}", R"({"permissions":null})", R"({"permissions":"all"})",
                      R"({"permissions":[false]})", R"({"permissions":["private-probe"]})",
                      R"({"permissions":["chat.use","chat.use"]})"})
        invalid(send("PUT", path, body));
    CHECK(ctx.users.permissionsForRole(staff.roleId) == original);
    invalid(send("POST", "/api/users",
        R"({"username":"invalidexample","full_name":"Example User","password":"TestOnly!247","status":"typo"})"));
    CHECK(!ctx.users.findByUsername("invalidexample"));
    invalid(send("POST", "/api/suppliers", R"({"name":"Test","status":false})"));
    invalid(send("POST", "/api/suppliers", R"({"name":"Test","email":[]})"));
    invalid(send("POST", "/api/notifications/9223372036854775808/read"));
    invalid(send("GET", "/api/members/+1"));
    invalid(send("GET", "/api/members", "", "status=typo"));
    invalid(send("GET", "/api/walkins", "", "kind=typo"));
    for (auto query : {"page=0", "page=bad", "page_size=101", "page_size=0", "page=-1"})
        invalid(send("GET", "/api/members", "", query));
    invalid(send("GET", "/api/suppliers", "", "status=typo"));
    for (auto query : {"with=bad", "with=--1", "with=-0", "after=-1", "after=1%00junk"})
        invalid(send("GET", "/api/chat/messages", "", query));
    CHECK(send("GET", "/api/chat/messages", "", "with=0&after=0").status == 200);
}

static void testAdminPages(Fixture& f, const AuthUser& staff, const AuthUser& admin) {
    ApiContext ctx(f.config, *f.db);
    Router router;
    registerNotificationRoutes(router, ctx);
    registerCatalogRoutes(router, ctx);
    auto send = [&](long long actor, std::string path, std::string query = "", int status = 200) {
        HttpRequest req;
        req.method = path.find("/read") == std::string::npos ? "GET" : "POST";
        req.path = path;
        req.query = query;
        req.cookies["epfr_sid"] = ctx.sessions.create(actor);
        req.headers["x-epfr"] = "1";
        HttpResponse res;
        CHECK(router.dispatch(req, res) && res.status == status);
        return Json::parse(res.body);
    };
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sqlite_master WHERE type='index' AND name IN "
                          "('idx_notifications_history','idx_notifications_ref','idx_members_type_name',"
                          "'idx_suppliers_status_name')") == 4);
    const std::string notes = "/api/notifications";
    // Clear only this fictional in-memory fixture. The oldest notice is the sole unread one.
    f.db->execute("DELETE FROM notifications");
    f.db->execute("WITH RECURSIVE seq(n) AS (VALUES(1) UNION ALL SELECT n+1 FROM seq WHERE n<211) "
                  "INSERT INTO notifications(user_id,kind,title,link,created_at,read_at) "
                  "SELECT ?, 'test', 'Example '||n, '', datetime('now'), "
                  "CASE WHEN n>1 THEN datetime('now') END FROM seq ORDER BY n", {staff.id});
    auto oldId = f.db->scalarInt("SELECT MIN(id) AS v FROM notifications");
    CHECK(send(staff.id, notes).at("items").size() == 200);
    auto preview = send(staff.id, notes, "filter=preview");
    CHECK(preview.at("items").size() == 8 && preview.at("unread").integer() == 1);
    CHECK(preview.at("items").at(size_t{0}).at("title").str() == "Example 211");
    auto end = send(staff.id, notes, "page_size=15&page=99");
    CHECK(end.at("total").integer() == 211 && end.at("page").integer() == 15 && end.at("items").size() == 1);
    auto unread = send(staff.id, notes, "filter=unread&page=1");
    CHECK(unread.at("total").integer() == 1 && unread.at("items").at(size_t{0}).at("id").integer() == oldId);
    CHECK(send(admin.id, notes, "page=1").at("total").integer() == 0);
    auto read = notes + "/" + std::to_string(oldId) + "/read";
    send(admin.id, read, "", 404);
    CHECK(send(staff.id, notes, "filter=preview").at("unread").integer() == 1);
    send(staff.id, read);
    CHECK(send(staff.id, notes, "filter=unread&page=1").at("items").size() == 0);
    send(staff.id, notes, "filter=bad", 400);
    send(staff.id, notes, "filter=preview&page=1", 400);
    send(staff.id, notes, "page_size=101", 400);
    for (int i = 1; i <= 4; ++i)
        f.db->execute("INSERT INTO suppliers(name,status,registered_at) VALUES (?,?,datetime('now'))",
                      {"SamplePage" + std::to_string(i), i == 1 ? "inactive" : "active"});
    auto suppliers = send(admin.id, "/api/suppliers", "search=SamplePage&status=active&page_size=2&page=2");
    CHECK(suppliers.at("total").integer() == 3 && suppliers.at("suppliers").size() == 1);
    CHECK(suppliers.at("suppliers").at(size_t{0}).at("name").str() == "SamplePage4");
    CHECK(send(admin.id, "/api/suppliers", "search=SamplePage").at("suppliers").size() == 4);
    send(admin.id, "/api/suppliers", "page=0", 400);
}

static void testChatWindows(Fixture& f, const AuthUser& staff, const AuthUser& admin) {
    ApiContext ctx(f.config, *f.db);
    Router router;
    registerChatRoutes(router, ctx);
    auto token = ctx.sessions.create(admin.id);
    auto peer = "with=" + std::to_string(staff.id);
    auto request = [&](std::string query, int status = 200, long long seen = 0) {
        HttpRequest req;
        req.method = seen ? "POST" : "GET";
        req.path = seen ? "/api/chat/messages/" + std::to_string(seen) + "/seen" : "/api/chat/messages";
        req.query = query;
        req.headers["x-epfr"] = "1";
        req.cookies["epfr_sid"] = token;
        HttpResponse res;
        CHECK(router.dispatch(req, res) && res.status == status);
        return Json::parse(res.body);
    };
    const auto start = ctx.chatData.insert(staff.id, admin.id, "hidden", {}, util::nowTimestamp());
    ctx.chatData.hide(start, admin.id);
    f.db->execute("WITH RECURSIVE seq(n) AS (VALUES(1) UNION ALL SELECT n+1 FROM seq WHERE n<2005) "
                  "INSERT INTO chat_messages(sender_id,recipient_id,body,created_at) "
                  "SELECT ?, ?, 'Example '||n, datetime('now') FROM seq ORDER BY n", {staff.id, admin.id});
    const auto window = peer + "&window=1";
    auto first = request(window);
    CHECK(first.at("messages").size() == 200 && first.at("has_newer").boolean());
    CHECK(!first.at("has_older").boolean());
    CHECK(first.at("messages").at(size_t{0}).at("id").integer() == start + 1);
    CHECK(ctx.chatData.unread(admin.id, staff.id) == 2005);
    request(peer, 404, start);
    request("with=0", 404, start + 1);
    request(window + "&from=2&before=3", 400);
    request(window + "&before=0", 400);
    request(window + "&from=bad", 400);
    request(window + "&after=1", 400);
    request(peer, 200, start + 200);
    auto second = request(window);
    CHECK(second.at("messages").at(size_t{0}).at("id").integer() == start + 201);
    CHECK(second.at("has_older").boolean() && second.at("has_newer").boolean());
    auto earlier = request(window + "&before=" + std::to_string(start + 201));
    CHECK(earlier.at("messages").dump() == first.at("messages").dump());
    auto jump = request(window + "&from=" + std::to_string(start + 3));
    CHECK(jump.at("messages").at(size_t{0}).at("body").str() == "Example 3");
    auto tail = request(window + "&from=" + std::to_string(start + 2001));
    CHECK(tail.at("messages").size() == 5 && !tail.at("has_newer").boolean());
    request(peer, 200, start + 1);
    CHECK(ctx.chatData.unread(admin.id, staff.id) == 1805);
    auto legacy = ctx.chatData.messages(admin.id, staff.id, start);
    CHECK(legacy.size() == 2000 && legacy.front().id == start + 1 && legacy.back().id == start + 2000);
    CHECK(ctx.chatData.messages(admin.id, staff.id, start + 2000).size() == 5);
}

static void testCustomerPrivacy(const AuthUser& staff, const AuthUser& admin) {
    Fixture f;
    testAdminPages(f, staff, admin);
    testChatWindows(f, staff, admin);
    ApiContext ctx(f.config, *f.db);
    Router router;
    registerMemberRoutes(router, ctx);
    auto send = [&](long long actor, std::string path, std::string query = "", std::string body = "") {
        HttpRequest req;
        req.method = body.empty() ? "GET" : "POST";
        req.path = path;
        req.query = query;
        req.body = body;
        req.headers["x-epfr"] = "1";
        req.cookies["epfr_sid"] = ctx.sessions.create(actor);
        HttpResponse res;
        CHECK(router.dispatch(req, res));
        return res;
    };
    auto created = send(staff.id, "/api/walkins", "",
        R"({"full_name":"Fictional Privacy Test","phone":"0917 000 0000","id_type":"Passport","id_number":"PRIVATE-123"})");
    CHECK(created.status == 201 && created.body.find("PRIVATE-123") == std::string::npos);
    auto id = Json::parse(created.body).at("id").integer();
    auto path = "/api/members/" + std::to_string(id);
    f.db->execute("UPDATE members SET notes = 'PRIVATE-NOTE', email = 'private@example.test' WHERE id = ?", {id});
    for (auto res : {send(staff.id, "/api/walkins"), send(admin.id, "/api/walkins"),
                     send(staff.id, "/api/members", "type=all"), send(admin.id, "/api/members", "type=walkin"),
                     send(staff.id, path)}) {
        CHECK(res.status == 200 && res.body.find("Fictional Privacy Test") != std::string::npos);
        CHECK(res.body.find("****") != std::string::npos && res.body.find("id_number") == std::string::npos);
        CHECK(res.body.find("PRIVATE-") == std::string::npos && res.body.find("private@example.test") == std::string::npos);
    }
    auto page = [&](long long actor, std::string url, std::string query) {
        auto res = send(actor, url, query);
        CHECK(res.status == 200 && res.body.find("PRIVATE-") == std::string::npos);
        return Json::parse(res.body);
    };
    for (int i = 1; i <= 3; ++i)
        f.db->execute("INSERT INTO members(member_no,full_name,created_at,updated_at) "
                      "VALUES (?, 'Fictional Same Name', datetime('now'), datetime('now'))",
                      {"PAGE-" + std::to_string(i)});
    auto all = page(staff.id, "/api/members", "");
    CHECK(!all.has("page") && all.at("members").size() > 2);
    for (int i = 1; i <= 2; ++i) {
        auto result = page(staff.id, "/api/members", "page_size=1&page=" + std::to_string(i));
        CHECK(result.at("total").integer() == (long long)all.at("members").size());
        CHECK(result.at("page").integer() == i && result.at("members").size() == 1);
        CHECK(result.at("members").at(size_t{0}).dump() == all.at("members").at(i - 1).dump());
        CHECK(!result.at("members").at(size_t{0}).has("total_spent"));
    }
    auto manager = page(admin.id, "/api/members", "page_size=1");
    CHECK(manager.at("members").at(size_t{0}).has("total_spent"));
    auto combined = page(staff.id, "/api/members", "type=all&search=Fictional%20Privacy&page=1");
    CHECK(combined.at("page_size").integer() == 15 && combined.at("total").integer() == 1);
    CHECK(combined.at("members").at(size_t{0}).at("id").integer() == id);
    auto filtered = page(staff.id, "/api/walkins", "search=Fictional%20Privacy&kind=new&page=999&page_size=1");
    CHECK(filtered.at("page").integer() == 1 && filtered.at("total").integer() == 1);
    CHECK(filtered.at("walkins").at(size_t{0}).at("id_masked").str() == "****");
    auto empty = page(staff.id, "/api/walkins", "search=Fictional%20Privacy&kind=regular&page=1");
    CHECK(empty.at("total").integer() == 0 && empty.at("walkins").size() == 0);
    CHECK(send(staff.id, path + "/edit").status == 403);
    for (auto url : {path, path + "/edit"}) {
        auto res = send(admin.id, url);
        CHECK(res.status == 200 && Json::parse(res.body).at("id_number").str() == "PRIVATE-123");
    }
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM admin_audit WHERE actor_id = ? AND action = ?",
                          {admin.id, "VIEW customer profile #" + std::to_string(id)}) == 2);
    f.db->execute("DELETE FROM role_permissions WHERE role_id = ? AND permission_id IN "
                  "(SELECT id FROM permissions WHERE code = 'sales.create')", {staff.roleId});
    CHECK(send(staff.id, path).status == 403);
    CHECK(send(staff.id, "/api/members", "type=all").status == 403);
    f.db->execute("CREATE TRIGGER reject_read BEFORE INSERT ON admin_audit BEGIN SELECT RAISE(IGNORE); END");
    auto blocked = send(admin.id, path);
    CHECK(blocked.status == 503 && blocked.body.find("PRIVATE-123") == std::string::npos);
}

static void testAuthAndRoles(Fixture& f) {
    std::cout << "login and roles\n";
    AuthUser staff = login(f, "staff1", "Staff@123");
    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser root = login(f, "SuperAdmin", "Super@123");  // case-insensitive username

    CHECK(staff.can("sales.create") && !staff.can("inventory.manage") && !staff.can("reports.view"));
    CHECK(admin.can("inventory.manage") && admin.can("reports.export") && !admin.can("settings.manage"));
    CHECK(root.isSuperAdmin() && root.can("db.manage") && root.can("roles.manage"));

    CHECK_THROWS(f.auth->login("staff1", "wrong"), 401);
    CHECK_THROWS(f.auth->login("nobody", "whatever"), 401);

    testAdminApi(f, staff);
    testAdminValidation(f, root, staff);
    testCustomerPrivacy(staff, admin);
    testAuditProtection(f, root, admin, staff);

    // admin cannot touch admins / super admins, staff accounts are fine
    auto superUser = f.users->findByUsername("superadmin");
    CHECK_THROWS(f.userService->resetPassword(admin, superUser->id, "NewPassw0rd"), 403);
    Json newStaff = Json::object();
    newStaff["username"] = "staff9";
    newStaff["full_name"] = "Test Staff";
    newStaff["password"] = "Password1";
    newStaff["role"] = "staff";
    User created = f.userService->create(admin, newStaff);
    CHECK(created.roleCode == "staff");
    newStaff["username"] = "boss2";
    newStaff["role"] = "admin";
    CHECK_THROWS(f.userService->create(admin, newStaff), 403);
    newStaff["username"] = "staff9";
    newStaff["role"] = "staff";
    CHECK_THROWS(f.userService->create(admin, newStaff), 409);  // duplicate username
    newStaff["username"] = "staff10";
    newStaff["password"] = "short";
    CHECK_THROWS(f.userService->create(admin, newStaff), 400);

    // a username can only be changed by its owner, even a super admin cannot rename someone else
    Json rename = Json::object();
    rename["full_name"] = "Test Staff";
    rename["username"] = "renamed9";
    CHECK_THROWS(f.userService->update(root, created.id, rename), 403);
    rename["username"] = "superadmin";
    CHECK_THROWS(f.userService->update(root, created.id, rename), 403);  // and taken or not, the owner rule comes first
    Json renameSelf = Json::object();
    renameSelf["full_name"] = "Demo Super Admin";
    renameSelf["username"] = "ab";
    CHECK_THROWS(f.userService->update(root, root.id, renameSelf), 400);  // too short
    renameSelf["username"] = "admin";
    CHECK_THROWS(f.userService->update(root, root.id, renameSelf), 409);  // taken
    renameSelf["username"] = "boss.root";
    CHECK(f.userService->update(root, root.id, renameSelf).username == "boss.root");
    renameSelf["username"] = "superadmin";
    CHECK(f.userService->update(root, root.id, renameSelf).username == "superadmin");

    // nobody can lock themselves out or remove the last super admin
    Json upd = Json::object();
    upd["full_name"] = "Demo Super Admin";
    upd["role"] = "admin";
    upd["status"] = "active";
    CHECK_THROWS(f.userService->update(root, root.id, upd), 400);
    CHECK_THROWS(f.userService->remove(root, root.id), 400);

    // an account with history is disabled, never deleted
    auto alex = f.users->findByUsername("staff1");
    CHECK(f.userService->remove(root, alex->id) == false);
    CHECK_THROWS(f.auth->login("staff1", "Staff@123"), 401);  // same as an unknown account
    // while a brand new account is really removed
    CHECK(f.userService->remove(root, created.id) == true);

    // role permissions
    auto roles = f.users->roles();
    long long staffRole = 0;
    for (auto& r : roles) if (r.code == "staff") staffRole = r.id;
    long long adminRole = 0;
    for (auto& r : roles) if (r.code == "admin") adminRole = r.id;
    const long long staff2 = f.users->findByUsername("staff2")->id;
    AuthUser staffUser = login(f, "staff2", "Staff@123");
    // the sales calendar belongs to the Super Admin alone; the Admin gets only the limited role editor
    CHECK(root.can("calendar.view") && !admin.can("calendar.view") && !staffUser.can("calendar.view"));
    CHECK(admin.can("roles.limited") && !admin.can("roles.manage") && root.can("roles.limited") && !staffUser.can("roles.limited"));
    CHECK_THROWS(f.userService->setRolePermissions(staffUser, staffRole, {"inventory.view"}), 403);
    CHECK_THROWS(f.userService->setRolePermissions(root, staffRole, {"roles.manage"}), 400);
    for (auto code : {"db.manage", "settings.manage", "users.manage", "roles.limited", "inventory.manage"})
        CHECK_THROWS(f.userService->setRolePermissions(root, staffRole, {code}), 403);
    CHECK(!crypto::verifyPassword("invalid", "pbkdf2_sha256$100000$00$00"));

    f.userService->setRolePermissions(admin, staffRole, {"inventory.view", "sales.create"});
    CHECK(f.auth->load(staff2)->can("inventory.view") && !f.auth->load(staff2)->can("settings.manage"));
    CHECK_THROWS(f.userService->setRolePermissions(admin, staffRole, {"inventory.view", "sales.create", "inventory.manage"}), 403);
    CHECK_THROWS(f.userService->setRolePermissions(admin, staffRole, {"inventory.view", "sales.create", "db.manage"}), 403);
    CHECK_THROWS(f.userService->setRolePermissions(admin, staffRole, {"inventory.view", "sales.create", "calendar.view"}), 403);
    CHECK_THROWS(f.userService->setRolePermissions(admin, staffRole, {"inventory.view", "sales.create", "roles.manage"}), 400);
    CHECK_THROWS(f.userService->setRolePermissions(admin, staffRole, {"nonsense"}), 400);
    CHECK_THROWS(f.userService->setRolePermissions(admin, adminRole, {"inventory.view"}), 403);  // only the Staff role
    CHECK(!f.auth->load(staff2)->can("inventory.manage") && !f.auth->load(staff2)->can("db.manage") && !f.auth->load(staff2)->can("calendar.view"));
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM role_permissions rp JOIN permissions p ON p.id = rp.permission_id "
                          "JOIN roles r ON r.id = rp.role_id WHERE p.code = 'calendar.view' AND r.code <> 'super_admin'") == 0);
    f.userService->setRolePermissions(root, staffRole, {"dashboard.view", "inventory.view", "sales.create", "sales.view_own"});
    CHECK(!f.auth->load(f.users->findByUsername("staff2")->id)->can("receipts.print"));
}

static void testInventory(Fixture& f) {
    std::cout << "inventory\n";
    AuthUser admin = login(f, "admin", "Admin@123");
    auto cats = f.catalog->categories();
    CHECK(cats.size() == 9);

    Json body = Json::object();
    body["name"] = "Test Product";
    body["sku"] = "tst-001";
    body["category_id"] = cats[0].id;
    body["purchase_price"] = 1.10;
    body["selling_price"] = 2.35;
    body["min_stock"] = 5;
    body["unit"] = "pc";
    body["quantity"] = 10;
    Product p = f.inventory->create(admin, body);
    CHECK(p.sku == "TST-001" && p.quantity == 10 && p.sellingCents == 235 && p.stockStatus() == "in_stock");

    Json dup = body;
    CHECK_THROWS(f.inventory->create(admin, dup), 409);
    Json noName = body;
    noName["name"] = "";
    noName["sku"] = "TST-002";
    CHECK_THROWS(f.inventory->create(admin, noName), 400);
    Json negative = body;
    negative["sku"] = "TST-003";
    negative["selling_price"] = -1;
    CHECK_THROWS(f.inventory->create(admin, negative), 400);

    // edit keeps the stock figure
    body["name"] = "Test Product Renamed";
    body["selling_price"] = 3.00;
    Product edited = f.inventory->update(admin, p.id, body);
    CHECK(edited.name == "Test Product Renamed" && edited.sellingCents == 300 && edited.quantity == 10);

    // stock adjustments
    Json adj = Json::object();
    adj["mode"] = "remove";
    adj["quantity"] = 6;
    adj["reason"] = "Damaged in storage";
    Product after = f.inventory->adjustStock(admin, p.id, adj);
    CHECK(after.quantity == 4 && after.stockStatus() == "low_stock");
    adj["quantity"] = 99;
    CHECK_THROWS(f.inventory->adjustStock(admin, p.id, adj), 400);   // below zero
    adj["quantity"] = 1;
    adj["reason"] = "";
    CHECK_THROWS(f.inventory->adjustStock(admin, p.id, adj), 400);   // reason required
    adj["mode"] = "set";
    adj["quantity"] = 0;
    adj["reason"] = "Recount";
    CHECK(f.inventory->adjustStock(admin, p.id, adj).stockStatus() == "out_of_stock");
    CHECK(f.inventory->movements(p.id).size() == 4 - 1);  // initial + 2 adjustments

    // filters and sorting
    ProductFilter flt;
    flt.search = "9mm";
    CHECK(f.inventory->list(flt).size() == 3);  // two 9mm boxes and the 7.62x39mm
    flt = ProductFilter();
    for (const auto& c : cats)
        if (c.name == "Handgun Ammunition") flt.categoryId = c.id;
    CHECK(f.inventory->list(flt).size() == 6);
    flt = ProductFilter();
    flt.stock = "out_of_stock";
    CHECK(f.inventory->list(flt).size() >= 2);
    flt = ProductFilter();
    flt.sortBy = "price";
    flt.descending = true;
    auto byPrice = f.inventory->list(flt);
    CHECK(byPrice.front().sellingCents >= byPrice.back().sellingCents);

    // unsold product can be deleted for real, a sold one is archived
    CHECK(f.inventory->remove(admin, p.id) == true);
    CHECK(!f.products->findById(p.id).has_value());
    auto sold = f.products->findBySku("AMM-9MM-115");
    CHECK(f.inventory->remove(admin, sold->id) == false);
    CHECK(f.products->findById(sold->id)->status == "archived");
    f.inventory->restore(admin, sold->id);

    // categories: used ones cannot be deleted
    CatalogService cs(*f.catalog);
    CHECK_THROWS(cs.deleteCategory(cats[0].id), 409);
    Json cat = Json::object();
    cat["name"] = "Temp Category";
    Category tmp = cs.createCategory(cat);
    CHECK_THROWS(cs.createCategory(cat), 409);
    cs.deleteCategory(tmp.id);
}

static void testSales(Fixture& f) {
    std::cout << "sales\n";
    AuthUser staff = login(f, "staff2", "Staff@123");
    AuthUser admin = login(f, "admin", "Admin@123");

    auto pen = f.products->findBySku("AMM-22LR-40");
    long long before = pen->quantity;

    CheckoutRequest req;
    req.lines = {{pen->id, 2}, {pen->id, 1}};  // same product twice is merged
    req.paymentMethod = "Cash";
    req.receivedCents = 5000;
    Sale s = f.salesService->checkout(staff, req);
    CHECK(s.items.size() == 1 && s.items[0].quantity == 3);
    CHECK(s.totalCents == pen->sellingCents * 3);
    CHECK(s.changeCents == 5000 - s.totalCents);
    CHECK(s.transactionNo.find("TXN-") == 0 && s.receiptNo.find("RCP-") == 0);
    CHECK(f.products->findById(pen->id)->quantity == before - 3);

    // validation: not enough cash, too much quantity, empty, negative, unknown payment, archived
    CheckoutRequest bad = req;
    bad.receivedCents = 100;
    CHECK_THROWS(f.salesService->checkout(staff, bad), 400);
    bad = req;
    bad.lines = {{pen->id, before + 100}};
    CHECK_THROWS(f.salesService->checkout(staff, bad), 400);
    bad = req;
    bad.lines.clear();
    CHECK_THROWS(f.salesService->checkout(staff, bad), 400);
    bad = req;
    bad.lines = {{pen->id, -1}};
    CHECK_THROWS(f.salesService->checkout(staff, bad), 400);
    bad = req;
    bad.paymentMethod = "Bitcoin";
    CHECK_THROWS(f.salesService->checkout(staff, bad), 400);
    CHECK_THROWS(SalesService::parseRequest(Json::parse(R"({"items":[{"product_id":1,"quantity":0}]})")), 400);
    CHECK_THROWS(SalesService::parseRequest(Json::parse(R"({"items":[{"product_id":1,"quantity":1.5}]})")), 400);
    // a failed sale leaves no trace
    CHECK(f.products->findById(pen->id)->quantity == before - 3);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales WHERE transaction_no = ?", {s.transactionNo}) == 1);

    // a mixed sale where the second line fails must roll the first one back
    auto three = f.products->findBySku("AMM-40-180");  // out of stock in the demo data
    long long penNow = f.products->findById(pen->id)->quantity;
    bad = req;
    bad.lines = {{pen->id, 1}, {three->id, 1}};
    CHECK_THROWS(f.salesService->checkout(staff, bad), 400);
    CHECK(f.products->findById(pen->id)->quantity == penNow);

    // card payments ignore the received amount
    CheckoutRequest card;
    card.lines = {{pen->id, 1}};
    card.paymentMethod = "Card";
    Sale cs = f.salesService->checkout(staff, card);
    CHECK(cs.receivedCents == cs.totalCents && cs.changeCents == 0);

    // transaction numbers are unique and sequential within a day
    CHECK(cs.transactionNo != s.transactionNo);

    // staff only see their own sales, admin sees all
    SaleFilter flt;
    for (const auto& sale : f.salesService->list(staff, flt)) CHECK(sale.userId == staff.id);
    CHECK(f.salesService->list(admin, flt).size() > f.salesService->list(staff, flt).size());
    CHECK_THROWS(f.salesService->get(staff, f.sales->list(SaleFilter{"", "", "", "", login(f, "admin", "Admin@123").id, 5})[0].id), 404);

    // void puts the stock back exactly once
    long long beforeVoid = f.products->findById(pen->id)->quantity;
    Sale voided = f.salesService->voidSale(admin, s.id, "Customer changed their mind");
    CHECK(voided.status == "voided");
    CHECK(f.products->findById(pen->id)->quantity == beforeVoid + 3);
    CHECK_THROWS(f.salesService->voidSale(admin, s.id, "again please"), 409);
    CHECK_THROWS(f.salesService->voidSale(admin, cs.id, ""), 400);

    // 4.1: member on the sale, transaction type, bad member input
    CHECK(s.transactionType == "sale" && s.memberId == 0);
    f.db->execute("INSERT INTO members (member_no, full_name, status, created_at, updated_at) VALUES "
                  "('T-ACTIVE', 'Test Active', 'active', '2026-01-01 00:00:00', '2026-01-01 00:00:00'), "
                  "('T-OFF', 'Test Inactive', 'inactive', '2026-01-01 00:00:00', '2026-01-01 00:00:00')");
    long long activeId = f.db->scalarInt("SELECT id AS v FROM members WHERE member_no = 'T-ACTIVE'");
    long long offId = f.db->scalarInt("SELECT id AS v FROM members WHERE member_no = 'T-OFF'");
    CheckoutRequest mreq;
    mreq.lines = {{pen->id, 1}};
    mreq.paymentMethod = "Card";
    mreq.memberId = activeId;
    Sale ms = f.salesService->checkout(staff, mreq);
    CHECK(ms.memberId == activeId && f.salesService->get(staff, ms.id).memberName == "Test Active");
    long long stockAfter = f.products->findById(pen->id)->quantity;
    mreq.memberId = offId;
    CHECK_THROWS(f.salesService->checkout(staff, mreq), 400);
    mreq.memberId = 999999;
    CHECK_THROWS(f.salesService->checkout(staff, mreq), 400);
    mreq.memberId = 0;
    mreq.transactionType = "rental";
    CHECK_THROWS(f.salesService->checkout(staff, mreq), 400);
    CHECK(f.products->findById(pen->id)->quantity == stockAfter);  // rejected requests change nothing
    CHECK_THROWS(SalesService::parseRequest(Json::parse(R"({"items":[{"product_id":1,"quantity":1}],"member_id":"abc"})")), 400);
    CHECK_THROWS(SalesService::parseRequest(Json::parse(R"({"items":[{"product_id":1,"quantity":1}],"member_id":null})")), 400);

    // walk-in customers: ID required, kept apart from members, no balances, may bring own equipment
    {
        MemberRepository wrepo(*f.db);
        MemberService wsvc(wrepo, *f.sales);
        CHECK_THROWS(wsvc.createWalkin(Json::parse(R"({"full_name":"Walk In"})")), 400);
        CHECK_THROWS(wsvc.createWalkin(Json::parse(R"({"full_name":"Walk In","id_type":"PhilHealth","id_number":"1"})")), 400);  // no contact number
        Member w = wsvc.createWalkin(Json::parse(R"({"full_name":"Walk In","phone":"0917 111 2222","id_type":"PhilHealth","id_number":"12-345"})"));
        CHECK(w.customerType == "walkin" && w.memberNo.find("CUS-") == 0 && w.idNumber == "12-345" && w.phone == "0917 111 2222");
        CHECK(wsvc.list("Walk In", "").empty() && wsvc.list("Walk In", "", "walkin").size() == 1);
        CHECK(!w.regular() && wsvc.walkins("Walk In", "", "regular").empty() && wsvc.walkins("Walk In", "", "new").size() == 1);
        {
            CheckoutRequest visit;
            visit.lines = {{pen->id, 1}};
            visit.paymentMethod = "Card";
            visit.memberId = w.id;
            Sale first = f.salesService->checkout(staff, visit);
            CHECK(!wsvc.get(w.id).regular());                    // one transaction is not enough
            Sale second = f.salesService->checkout(staff, visit);
            CHECK(wsvc.get(w.id).regular() && wsvc.walkins("Walk In", "", "regular").size() == 1);
            CHECK(wsvc.walkins("Walk In", "", "new").empty() && wsvc.walkins("Walk In", "", "all").size() == 1);
            visit.paymentTerms = "unpaid";
            CHECK_THROWS(f.salesService->checkout(staff, visit), 400);  // balances stay members only
            f.salesService->voidSale(admin, second.id, "Test cleanup");
            CHECK(!wsvc.get(w.id).regular());                    // a voided visit does not count
            f.salesService->voidSale(admin, first.id, "Test cleanup");
        }
        // a regular customer becomes a member only with an admin's or super admin's credentials
        {
            Member w2 = wsvc.createWalkin(Json::parse(R"({"full_name":"Promote Me","phone":"0917 333 4444","id_type":"Passport","id_number":"P-77"})"));
            CHECK_THROWS(wsvc.changeType(w2.id, "walkin", admin.id), 409);   // already a new walk-in
            CHECK_THROWS(wsvc.changeType(w2.id, "nonsense", admin.id), 400);
            Member asRegular = wsvc.changeType(w2.id, "regular", admin.id);  // promised to keep coming
            CHECK(asRegular.regular() && asRegular.customerType == "walkin" && asRegular.memberNo == w2.memberNo);
            CHECK_THROWS(wsvc.changeType(w2.id, "regular", admin.id), 409);
            CHECK_THROWS(wsvc.changeType(w2.id, "walkin", admin.id), 409);   // a regular customer never goes back to walk-in
            Member direct = wsvc.createWalkin(Json::parse(R"({"full_name":"Promised Regular","phone":"0917 555 6666","id_type":"Passport","id_number":"P-78","regular":true})"));
            CHECK(direct.regular() && direct.customerType == "walkin");
            CheckoutRequest visit;
            visit.lines = {{pen->id, 1}};
            visit.paymentMethod = "Card";
            visit.memberId = w2.id;
            Sale a = f.salesService->checkout(staff, visit);
            Sale b = f.salesService->checkout(staff, visit);
            CHECK_THROWS(f.auth->approver("staff1", "Staff@123"), 400);  // staff cannot approve
            CHECK_THROWS(f.auth->approver("admin", "wrong"), 400);
            CHECK_THROWS(f.auth->approver("nobody", "x"), 400);
            CHECK_THROWS(f.auth->approver("", ""), 400);
            CHECK(f.auth->approver("admin", "Admin@123").roleCode == "admin");
            CHECK_THROWS(wsvc.changeType(w2.id, "walkin", admin.id), 409);  // two transactions: stays regular
            Member promoted = wsvc.changeType(w2.id, "member", admin.id);
            CHECK(promoted.id == w2.id && promoted.customerType == "member" && promoted.memberNo == w2.memberNo);
            CHECK(wsvc.list("Promote Me", "").size() == 1 && wsvc.walkins("Promote Me", "", "all").empty());
            CHECK_THROWS(wsvc.changeType(w2.id, "member", admin.id), 409);  // already a member
            CHECK(f.salesService->checkout(staff, visit).id > 0);  // history and selling still work for the same record
            // membership ended: needs a reason (3 to 200 characters); same record, same number; the reason is kept
            CHECK_THROWS(wsvc.changeType(w2.id, "regular", admin.id, ""), 400);
            CHECK_THROWS(wsvc.changeType(w2.id, "regular", admin.id, "  ab "), 400);
            CHECK_THROWS(wsvc.changeType(w2.id, "regular", admin.id, std::string(201, 'x')), 400);
            CHECK_THROWS(wsvc.changeType(w2.id, "walkin", admin.id, "Membership expired"), 409);  // not even then
            CHECK(wsvc.get(w2.id).customerType == "member");  // the refusals changed nothing
            Member ended = wsvc.changeType(w2.id, "regular", admin.id, "  Membership expired ");
            CHECK(ended.customerType == "walkin" && ended.regular() && ended.memberNo == w2.memberNo);
            CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM customer_type_log WHERE member_id = ? AND from_type = 'member' "
                                  "AND to_type = 'regular' AND reason = 'Membership expired' AND changed_by = ?",
                                  {w2.id, admin.id}) == 1);
            CHECK_THROWS(wsvc.changeType(w2.id, "regular", admin.id, "Again"), 409);  // already regular, nothing logged
            CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM customer_type_log WHERE member_id = ?", {w2.id}) == 2);
            auto events = wrepo.membershipHistory(w2.id);
            CHECK(events.size() == 2 && events.front().event == "activated" && events.back().event == "terminated");
            f.salesService->voidSale(admin, a.id, "Test cleanup");
            f.salesService->voidSale(admin, b.id, "Test cleanup");
        }
        CheckoutRequest wr;
        wr.lines = {{pen->id, 1}};
        wr.memberId = w.id;
        wr.paymentMethod = "E-Wallet";
        wr.paymentTerms = "unpaid";
        CHECK_THROWS(f.salesService->checkout(staff, wr), 400);
        wr.paymentTerms = "full";
        wr.receivedCents = 1;
        CHECK_THROWS(f.salesService->checkout(staff, wr), 400);  // less than the total
        wr.receivedCents = pen->sellingCents + 500;
        Sale ws = f.salesService->checkout(staff, wr);
        CHECK(ws.customerType == "walkin" && ws.changeCents == 500 && ws.paymentStatus == "paid");
        f.salesService->voidSale(admin, ws.id, "Test cleanup");
        f.db->execute("UPDATE sales SET member_id = NULL WHERE member_id = ?", {w.id});
        wsvc.remove(w.id);
    }

    f.salesService->voidSale(admin, ms.id, "Test cleanup");

    // 4.2 / 4.3: services, rentals, member-owned equipment
    RentalRepository rrepo(*f.db);
    RentalService rsvc(rrepo, *f.sales);
    auto body = [](const char* text) { return Json::parse(text); };
    ServiceItem lane = rsvc.saveService(0, body(R"({"name":"Lane fee","price":10})"));
    CHECK_THROWS(rsvc.saveService(0, body(R"({"name":"Lane fee","price":5})")), 409);
    CHECK_THROWS(rsvc.saveService(0, body(R"({"name":"Bad","price":-1})")), 400);
    RentalAsset gun = rsvc.saveAsset(0, body(R"({"asset_code":"R-001","name":"Test Pistol","rate":15})"));
    CHECK_THROWS(rsvc.saveAsset(0, body(R"({"asset_code":"R-001","name":"Dup","rate":1})")), 409);
    MemberEquipment own = rsvc.addEquipment(activeId, body(R"({"description":"Own rifle"})"));
    CHECK_THROWS(rsvc.addEquipment(999999, body(R"({"description":"x"})")), 404);

    auto extra = [](const char* t, long long id, long long qty, const char* due) {
        SaleExtra x;
        x.type = t;
        x.refId = id;
        x.quantity = qty;
        x.dueAt = due;
        return x;
    };
    long long stockBefore = f.products->findById(pen->id)->quantity;
    long long itemRows = f.db->scalarInt("SELECT COUNT(*) AS v FROM sale_items");
    CheckoutRequest rr;
    rr.paymentMethod = "Card";
    rr.extras = {extra("rental", gun.id, 1, "2099-01-01T10:00")};
    CHECK_THROWS(f.salesService->checkout(staff, rr), 400);  // rentals need a member
    rr.memberId = activeId;
    rr.extras = {extra("rental", gun.id, 1, "2000-01-01T10:00")};
    CHECK_THROWS(f.salesService->checkout(staff, rr), 400);  // due in the past
    rr.extras = {extra("rental", gun.id, 1, "tomorrow")};
    CHECK_THROWS(f.salesService->checkout(staff, rr), 400);
    rr.extras = {extra("service", lane.id, 2, ""), extra("rental", gun.id, 1, "2099-01-01T10:00"),
                 extra("member_owned", own.id, 1, "")};
    Sale rs = f.salesService->checkout(staff, rr);
    CHECK(rs.transactionType == "rental" && rs.totalCents == 3500 && rs.extras.size() == 3 && rs.items.empty());
    CHECK(f.products->findById(pen->id)->quantity == stockBefore);              // no stock effect
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sale_items") == itemRows);  // not a product sale
    CHECK(rrepo.asset(gun.id)->rented);
    rr.extras = {extra("rental", gun.id, 1, "2099-01-01T10:00")};
    CHECK_THROWS(f.salesService->checkout(staff, rr), 409);  // already out
    rr.extras = {extra("member_owned", own.id, 1, "")};
    rr.memberId = offId;
    CHECK_THROWS(f.salesService->checkout(staff, rr), 400);  // inactive member

    // a request from the app needs a firearm, rented or the customer's own
    CHECK(RentalService::isFirearm("sniper") && !RentalService::isFirearm("earmuffs"));
    CHECK_THROWS(rsvc.addEquipment(activeId, body(R"({"description":"x","equipment_type":"tank"})")), 400);
    {
        CheckoutRequest need;
        need.requireFirearm = true;
        need.paymentMethod = "Card";
        need.memberId = activeId;
        need.lines = {{pen->id, 1}};
        long long salesNow = f.db->scalarInt("SELECT COUNT(*) AS v FROM sales");
        CHECK_THROWS(f.salesService->checkout(staff, need), 400);
        MemberEquipment muffs = rsvc.addEquipment(activeId, body(R"({"description":"Muffs","equipment_type":"earmuffs"})"));
        need.extras = {extra("member_owned", muffs.id, 1, "")};
        CHECK_THROWS(f.salesService->checkout(staff, need), 400);  // earmuffs are not a firearm
        CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales") == salesNow);
        // a firearm needs all of its gun info and a LTOPF that has not expired
        CHECK_THROWS(rsvc.addEquipment(activeId, body(R"({"description":"My 9mm","equipment_type":"pistol"})")), 400);
        CHECK_THROWS(rsvc.addEquipment(activeId, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1","ltopf_control_no":"C-1"})")), 400);  // no expiry
        CHECK_THROWS(rsvc.addEquipment(activeId, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1","ltopf_expiry":"2099-01-01"})")), 400);  // no control no.
        CHECK_THROWS(rsvc.addEquipment(activeId, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1","ltopf_control_no":"C-1","ltopf_expiry":"soon"})")), 400);
        CHECK_THROWS(rsvc.addEquipment(activeId, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1","ltopf_control_no":"C-1","ltopf_expiry":"2000-01-01"})")), 400);  // expired
        MemberEquipment pistolOwn = rsvc.addEquipment(activeId, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1","ltopf_control_no":"C-1","ltopf_expiry":"2099-01-01"})"));
        CHECK(rrepo.equipment(pistolOwn.id)->model == "G17" && rrepo.equipment(pistolOwn.id)->ltopfExpiry == "2099-01-01" &&
              rrepo.equipment(pistolOwn.id)->ltopfControlNo == "C-1");
        // equipment can be corrected later; the owner stays, and the same rules apply
        MemberEquipment fixed = rsvc.updateEquipment(pistolOwn.id, body(R"({"description":"My 9mm Glock","equipment_type":"pistol","model":"G17 Gen4","caliber":"9mm","serial_no":"S2","ltopf_control_no":"C-2","ltopf_expiry":"2098-05-05"})"));
        CHECK(fixed.memberId == activeId && fixed.description == "My 9mm Glock" && fixed.model == "G17 Gen4" && fixed.serialNo == "S2" && fixed.ltopfExpiry == "2098-05-05");
        CHECK_THROWS(rsvc.updateEquipment(pistolOwn.id, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1"})")), 400);  // gun info is still required
        CHECK_THROWS(rsvc.updateEquipment(pistolOwn.id, body(R"({"description":"My 9mm","equipment_type":"pistol","model":"G17","caliber":"9mm","serial_no":"S1","ltopf_control_no":"C-1","ltopf_expiry":"2000-01-01"})")), 400);  // a new expiry in the past
        CHECK_THROWS(rsvc.updateEquipment(999999, body(R"({"description":"x"})")), 404);
        // delete: unused records go to the Recycle Bin, ones used on a sale or rental must stay
        MemberEquipment spare = rsvc.addEquipment(activeId, body(R"({"description":"Spare holster","equipment_type":"holster"})"));
        rsvc.removeEquipment(spare.id, 0);
        CHECK(!rrepo.equipment(spare.id));
        CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM recycle_bin WHERE entity = 'customer_equipment'") == 1);
        CHECK_THROWS(rsvc.removeEquipment(spare.id, 0), 404);
        CHECK_THROWS(rsvc.removeEquipment(own.id, 0), 409);  // it is on a sale
        ServiceItem spareService = rsvc.saveService(0, body(R"({"name":"Spare service","price":1})"));
        rsvc.removeService(spareService.id, 0);
        CHECK(!rrepo.service(spareService.id));
        CHECK_THROWS(rsvc.removeService(lane.id, 0), 409);  // sold above
        RentalAsset spareAsset = rsvc.saveAsset(0, body(R"({"asset_code":"R-SPARE","name":"Spare muffs","rate":1})"));
        rsvc.removeAsset(spareAsset.id, 0);
        CHECK(!rrepo.asset(spareAsset.id));
        CHECK_THROWS(rsvc.removeAsset(gun.id, 0), 409);  // rented above
        need.extras = {extra("member_owned", pistolOwn.id, 1, "")};
        Sale ok = f.salesService->checkout(staff, need);
        CHECK(ok.extras.size() == 1);
        f.salesService->voidSale(admin, ok.id, "Test cleanup");
        CHECK(SalesService::parseRequest(Json::parse(R"({"items":[{"product_id":1,"quantity":1}],"member_id":1})")).requireFirearm);
    }

    auto open = rrepo.rentals(true);
    CHECK(open.size() == 1 && open[0].dueAt == "2099-01-01 10:00:00");
    // several units: the same record can be rented again until all of them are out
    rsvc.saveAsset(gun.id, body(R"({"asset_code":"R-001","name":"Test Pistol","rate":15,"units":2})"));
    CHECK(!rrepo.asset(gun.id)->rented);
    rr.memberId = activeId;
    rr.extras = {extra("rental", gun.id, 1, "2099-01-01T10:00")};
    Sale second = f.salesService->checkout(staff, rr);
    CHECK(rrepo.asset(gun.id)->rented && rrepo.asset(gun.id)->rentedUnits == 2);
    CHECK_THROWS(f.salesService->checkout(staff, rr), 409);
    CHECK_THROWS(rsvc.saveAsset(gun.id, body(R"({"asset_code":"R-001","name":"Test Pistol","rate":15,"units":1})")), 409);
    CHECK_THROWS(rsvc.saveAsset(gun.id, body(R"({"asset_code":"R-001","name":"Test Pistol","rate":15,"units":0})")), 400);
    f.salesService->voidSale(admin, second.id, "Test cleanup");
    // returned damaged: it must say what is wrong, then it is listed under Damage reports with who took it back
    CHECK_THROWS(rsvc.returnRental(open[0].id, staff.id, body(R"({"damaged":true})")), 400);
    CHECK_THROWS(rsvc.returnRental(open[0].id, staff.id, body(R"({"damaged":true,"damage_notes":"Cracked grip","damage_cost":-5})")), 400);
    CHECK(rrepo.damaged().empty());
    Rental damagedBack = rsvc.returnRental(open[0].id, staff.id, body(R"({"damaged":true,"damage_notes":"Cracked grip","damage_cost":250.5})"));
    CHECK(damagedBack.status == "returned" && damagedBack.damaged && damagedBack.damageStatus == "open" && damagedBack.damageCostCents == 25050);
    CHECK(damagedBack.returnedBy == staff.fullName && !damagedBack.releasedBy.empty());
    CHECK(rrepo.damaged().size() == 1 && rrepo.damaged()[0].damageNotes == "Cracked grip");
    CHECK(rsvc.markRepaired(damagedBack.id).damageStatus == "repaired");
    CHECK_THROWS(rsvc.markRepaired(damagedBack.id), 409);
    CHECK_THROWS(rsvc.markRepaired(999999), 404);
    CHECK_THROWS(rsvc.returnRental(open[0].id, staff.id, body("{}")), 409);
    CHECK(!rrepo.asset(gun.id)->rented);
    rsvc.saveAsset(gun.id, body(R"({"asset_code":"R-001","name":"Test Pistol","rate":15,"status":"maintenance"})"));
    rr.memberId = activeId;
    rr.extras = {extra("rental", gun.id, 1, "2099-01-01T10:00")};
    CHECK_THROWS(f.salesService->checkout(staff, rr), 400);  // in maintenance
    rsvc.saveAsset(gun.id, body(R"({"asset_code":"R-001","name":"Test Pistol","rate":15})"));
    Sale rs2 = f.salesService->checkout(staff, rr);
    f.salesService->voidSale(admin, rs2.id, "Test cleanup");
    CHECK(!rrepo.asset(gun.id)->rented);  // voiding cancels the rental

    f.salesService->voidSale(admin, rs.id, "Test cleanup");

    // 4.4: payment terms, statuses, later payments and refunds
    CheckoutRequest pr;
    pr.lines = {{pen->id, 2}};
    pr.paymentMethod = "E-Wallet";
    pr.paymentTerms = "partial";
    pr.receivedCents = 100;
    CHECK_THROWS(f.salesService->checkout(staff, pr), 400);  // a balance needs a member
    pr.memberId = activeId;
    pr.receivedCents = 0;
    CHECK_THROWS(f.salesService->checkout(staff, pr), 400);
    pr.receivedCents = pen->sellingCents * 2;
    CHECK_THROWS(f.salesService->checkout(staff, pr), 400);  // that is not partial
    pr.receivedCents = 100;
    Sale part = f.salesService->checkout(staff, pr);
    CHECK(part.paymentStatus == "partial" && part.paidCents == 100 && part.paymentMethod == "E-Wallet");
    CHECK(part.payments.size() == 1);
    auto pay = [](const char* t) { return Json::parse(t); };
    CHECK_THROWS(f.salesService->addPayment(staff, part.id, pay(R"({"payment_method":"Cash","amount":999999})")), 400);
    CHECK_THROWS(f.salesService->addPayment(staff, part.id, pay(R"({"payment_method":"Gold","amount":1})")), 400);
    CHECK_THROWS(f.salesService->addPayment(staff, part.id, pay(R"({"payment_method":"Cash","amount":0})")), 400);
    Json rest = Json::object();
    rest["payment_method"] = "Online Banking";
    rest["amount"] = util::fromCents(part.totalCents - 100);
    Sale full = f.salesService->addPayment(staff, part.id, rest);
    CHECK(full.paymentStatus == "paid" && full.paidCents == full.totalCents && full.payments.size() == 2);
    CHECK_THROWS(f.salesService->addPayment(staff, part.id, rest), 409);
    Sale back = f.salesService->voidSale(admin, part.id, "Refund test");
    CHECK(back.paymentStatus == "refunded" && back.paidCents == 0 && back.payments.back().kind == "refund");
    pr.paymentTerms = "unpaid";
    Sale later = f.salesService->checkout(staff, pr);
    CHECK(later.paymentStatus == "unpaid" && later.paidCents == 0 && later.payments.empty());
    f.salesService->voidSale(admin, later.id, "Test cleanup");

    // 4.5: a failure half way through saving leaves nothing behind
    long long salesRows = f.db->scalarInt("SELECT COUNT(*) AS v FROM sales");
    long long moveRows = f.db->scalarInt("SELECT COUNT(*) AS v FROM inventory_movements");
    long long payRows = f.db->scalarInt("SELECT COUNT(*) AS v FROM payments");
    long long qtyNow = f.products->findById(pen->id)->quantity;
    f.db->execute("CREATE TRIGGER fail_receipt BEFORE INSERT ON receipts BEGIN SELECT RAISE(ABORT, 'boom'); END");
    CheckoutRequest boom;
    boom.lines = {{pen->id, 1}};
    boom.paymentMethod = "Card";
    bool failed = false;
    try { f.salesService->checkout(staff, boom); } catch (const std::exception&) { failed = true; }
    f.db->execute("DROP TRIGGER fail_receipt");
    CHECK(failed);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales") == salesRows);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM inventory_movements") == moveRows);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM payments") == payRows);
    CHECK(f.products->findById(pen->id)->quantity == qtyNow);

    f.db->execute("DELETE FROM rentals");
    f.db->execute("UPDATE sales SET member_id = NULL WHERE member_id IN (?, ?)", {activeId, offId});
    f.db->execute("UPDATE sale_lines SET member_equipment_id = NULL");
    f.db->execute("DELETE FROM members WHERE member_no IN ('T-ACTIVE', 'T-OFF')");
}

static void testReportsAndExports(Fixture& f) {
    std::cout << "reports and exports\n";
    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser staff = login(f, "staff2", "Staff@123");
    ReportService reports(*f.reportData, *f.products);

    Json d = reports.dashboard(admin, "", "");
    CHECK(d.at("inventory").at("total_products").integer() == 30);
    CHECK(d.at("charts").at("daily").size() == 30);
    CHECK(d.at("charts").at("monthly").size() == 12);
    CHECK(d.at("sales").at("total").number() > 0);

    // dashboard totals must match the database
    double dbTotal = f.db->scalarDouble(
        "SELECT COALESCE(SUM(total_amount),0) AS v FROM sales WHERE status='completed' AND created_at >= ? AND created_at < ?",
        {util::addDays(util::today(), -29) + " 00:00:00", util::addDays(util::today(), 1) + " 00:00:00"});
    CHECK(std::abs(d.at("sales").at("total").number() - dbTotal) < 0.005);
    double daySum = 0;
    for (const auto& b : d.at("charts").at("daily").items()) daySum += b.at("total").number();
    CHECK(std::abs(daySum - dbTotal) < 0.01);

    // staff dashboard has no sales numbers
    Json sd = reports.dashboard(staff, "", "");
    CHECK(!sd.has("sales") && !sd.at("charts").has("daily"));

    CHECK_THROWS(reports.dashboard(admin, "2026-12-01", "2026-11-01"), 400);
    CHECK_THROWS(reports.dashboard(admin, "garbage", ""), 400);

    Json week = reports.salesReport("2026-10-01", "2026-11-24", "week");
    CHECK(week.at("series").size() >= 8);
    Json inv = reports.inventoryReport();
    CHECK(inv.at("rows").size() == 30);

    ExportService ex(*f.products, *f.sales);
    CsvFile c1 = ex.inventory();
    CHECK(c1.content.compare(0, 3, "\xEF\xBB\xBF") == 0);
    CHECK(c1.content.find("Product Code,Product Name") != std::string::npos);
    CsvFile c2 = ex.transactions("", "");
    CHECK(c2.content.find("TXN-") != std::string::npos && c2.filename.find("transaction_history_") == 0);
    CsvFile c3 = ex.salesRecords("", "");
    CHECK(c3.content.find("Voided") != std::string::npos);
    CHECK(ex.inventoryReport().content.find("TOTAL") != std::string::npos);
}

static void testMigrationsAndSubcategories(Fixture& f) {
    std::cout << "migrations and subcategories\n";
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM schema_migrations WHERE version = '001'") == 1);
    CHECK(migrator::migrate(*f.db, f.config) == 0);  // already applied, nothing runs twice
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM products WHERE subcategory_id IS NOT NULL") == 0);
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM categories WHERE inventory_type <> 'general'") == 0);

    AuthUser admin = login(f, "admin", "Admin@123");
    CatalogService svc(*f.catalog);

    auto json = [](std::initializer_list<std::pair<const char*, std::string>> kv) {
        Json j = Json::object();
        for (const auto& p : kv) j[p.first] = p.second;
        return j;
    };

    Category ammo = svc.createCategory(json({{"name", "Test Ammo"}, {"inventory_type", "ammunition"}}));
    CHECK(ammo.inventoryType == "ammunition");
    CHECK_THROWS(svc.createCategory(json({{"name", "Bad Type"}, {"inventory_type", "weapons"}})), 400);
    Category rental = svc.createCategory(json({{"name", "Test Rental"}, {"inventory_type", "rental"}}));
    Category plain = svc.createCategory(json({{"name", "Test Plain"}}));
    CHECK(plain.inventoryType == "general");

    Subcategory c22 = svc.createSubcategory(ammo.id, json({{"name", ".22"}}));
    Subcategory c40 = svc.createSubcategory(ammo.id, json({{"name", ".40"}}));
    CHECK(c22.categoryId == ammo.id && c22.name == ".22");
    CHECK_THROWS(svc.createSubcategory(ammo.id, json({{"name", ".22"}})), 409);
    CHECK_THROWS(svc.createSubcategory(ammo.id, json({{"name", ".22 "}})), 409);   // spaces are trimmed
    CHECK_THROWS(svc.createSubcategory(ammo.id, json({{"name", ""}})), 400);
    CHECK_THROWS(svc.createSubcategory(999999, json({{"name", "x"}})), 404);
    Subcategory pistol = svc.createSubcategory(rental.id, json({{"name", "Pistol"}}));
    svc.createSubcategory(rental.id, json({{"name", "Rifle"}}));
    svc.createSubcategory(plain.id, json({{"name", "Pistol"}}));                   // same name, other category: fine
    CHECK(svc.category(ammo.id).subcategories.size() == 2);
    CHECK_THROWS(svc.updateSubcategory(c40.id, json({{"name", ".22"}})), 409);
    CHECK(svc.updateSubcategory(c40.id, json({{"name", ".40 S&W"}})).name == ".40 S&W");

    // products and subcategories
    Json body = Json::object();
    body["name"] = "Sub Test Product";
    body["sku"] = "SUB-001";
    body["category_id"] = ammo.id;
    body["subcategory_id"] = c22.id;
    body["purchase_price"] = 1;
    body["selling_price"] = 2;
    body["min_stock"] = 1;
    body["unit"] = "box";
    body["quantity"] = 5;
    Product p = f.inventory->create(admin, body);
    CHECK(p.subcategoryId == c22.id && p.subcategoryName == ".22" && p.inventoryType == "ammunition");

    Json wrong = body;
    wrong["sku"] = "SUB-002";
    wrong["subcategory_id"] = pistol.id;   // belongs to another category
    CHECK_THROWS(f.inventory->create(admin, wrong), 400);
    wrong["subcategory_id"] = 999999;
    CHECK_THROWS(f.inventory->create(admin, wrong), 400);

    ProductFilter bySub;
    bySub.subcategoryId = c22.id;
    CHECK(f.products->list(bySub).size() == 1);
    ProductFilter byType;
    byType.inventoryType = "ammunition";
    CHECK(f.products->list(byType).size() == 1);

    // deletion rules
    CHECK_THROWS(svc.deleteSubcategory(c22.id), 409);   // a product uses it
    CHECK_THROWS(svc.deleteCategory(ammo.id), 409);     // it still has subcategories
    svc.deleteSubcategory(c40.id);                      // unused, so it can go

    // moving the product to another category requires a matching subcategory choice
    Json move = body;
    move["category_id"] = plain.id;
    CHECK_THROWS(f.inventory->update(admin, p.id, move), 400);
    move["subcategory_id"] = 0;
    CHECK(f.inventory->update(admin, p.id, move).subcategoryId == 0);
    svc.deleteSubcategory(c22.id);
    CHECK(svc.category(ammo.id).subcategories.empty());

    CHECK(f.inventory->remove(admin, p.id));  // keep the shared fixture as the later report tests expect it
}

static void testMembers(Fixture& f) {
    std::cout << "members\n";
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM schema_migrations WHERE version = '002'") == 1);

    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser staff = login(f, "staff2", "Staff@123");
    // (an earlier test resets the staff role, so staff are only checked for the manage right here)
    CHECK(!staff.can("members.manage"));
    CHECK(admin.can("members.view") && admin.can("members.manage"));
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM permissions WHERE code IN ('members.view', 'members.manage')") == 2);

    MemberRepository repo(*f.db);
    MemberService svc(repo, *f.sales);
    auto json = [](std::initializer_list<std::pair<const char*, std::string>> kv) {
        // every customer needs a contact number and a presented ID, so tests start from valid ones
        Json j = Json::object();
        j["phone"] = std::string("0917 000 0000");
        j["id_type"] = std::string("Passport");
        j["id_number"] = std::string("P-0001");
        for (const auto& p : kv) j[p.first] = p.second;
        return j;
    };
    {
        Json noPhone = Json::parse(R"({"full_name":"No Phone","id_type":"Passport","id_number":"P-1"})");
        Json noId = Json::parse(R"({"full_name":"No Id","phone":"0917 000 0000"})");
        Json badId = Json::parse(R"({"full_name":"Bad Id","phone":"0917 000 0000","id_type":"Library card","id_number":"1"})");
        Json noNumber = Json::parse(R"({"full_name":"No Number","phone":"0917 000 0000","id_type":"Passport"})");
        CHECK_THROWS(svc.create(admin.id, noPhone), 400);
        CHECK_THROWS(svc.create(admin.id, noId), 400);
        CHECK_THROWS(svc.create(admin.id, badId), 400);
        CHECK_THROWS(svc.create(admin.id, noNumber), 400);
    }

    Member a = svc.create(admin.id, json({{"full_name", "Test Member One"}, {"phone", "+1 (915) 555-0100"}, {"email", "one@example.test"}}));
    CHECK(a.memberNo == "CUS-00001" && a.status == "active");
    auto history = repo.membershipHistory(a.id);
    CHECK(history.size() == 1 && history.front().event == "activated" &&
          history.front().actorId == admin.id && history.front().changedAt == a.createdAt);
    CHECK_THROWS(svc.changeType(a.id, "member", admin.id), 409);
    CHECK(repo.membershipHistory(a.id).size() == 1);
    svc.changeType(a.id, "regular", admin.id, "Fictional reason");
    svc.changeType(a.id, "member", admin.id);
    history = repo.membershipHistory(a.id);
    CHECK(history.size() == 3 && history[1].event == "terminated" && history[1].reason == "Fictional reason" &&
          history[2].event == "reactivated" && history[2].actorId == admin.id);
    // Simulate an unavailable event log. Neither the profile nor its type may change on failure.
    f.db->execute("CREATE TRIGGER reject_event BEFORE INSERT ON customer_type_log BEGIN SELECT RAISE(ABORT,'test'); END");
    bool rejected = false;
    try { svc.changeType(a.id, "regular", admin.id, "Test failure"); } catch (const DbError&) { rejected = true; }
    CHECK(rejected && svc.get(a.id).customerType == "member");
    rejected = false;
    try { svc.create(admin.id, json({{"full_name", "Rollback Example"}})); } catch (const DbError&) { rejected = true; }
    CHECK(rejected && f.db->scalarInt("SELECT COUNT(*) AS v FROM members WHERE full_name = 'Rollback Example'") == 0);
    f.db->execute("DROP TRIGGER reject_event");
    Member b = svc.create(admin.id, json({{"full_name", "Test Member Two"}}));
    CHECK(b.memberNo == "CUS-00002");
    CHECK_THROWS(svc.create(admin.id, json({{"full_name", ""}})), 400);
    CHECK_THROWS(svc.create(admin.id, json({{"full_name", "X"}, {"email", "not-an-email"}})), 400);
    CHECK_THROWS(svc.create(admin.id, json({{"full_name", "X"}, {"phone", "call me"}})), 400);
    CHECK_THROWS(svc.create(admin.id, json({{"full_name", "X"}, {"status", "banned"}})), 400);
    CHECK_THROWS(svc.create(admin.id, json({{"full_name", "X"}, {"photo", "../secret.png"}})), 400);
    CHECK_THROWS(svc.create(admin.id, json({{"full_name", "X"}, {"photo", "http://evil.test/a.png"}})), 400);
    CHECK_THROWS(svc.get(999999), 404);

    // a number typed in by the client is ignored: the system assigns it
    Member c = svc.create(admin.id, json({{"full_name", "Test Member Three"}, {"member_no", "TYPED-1"}}));
    CHECK(c.memberNo == "CUS-00003");
    CHECK(svc.create(admin.id, json({{"full_name", "Test Member Four"}})).memberNo == "CUS-00004");

    // update keeps the photo unless a new one is sent
    Member withPhoto = svc.update(a.id, json({{"full_name", "Test Member One"}, {"photo", "uploads/abc123.png"}}));
    CHECK(withPhoto.photo == "uploads/abc123.png");
    CHECK(svc.update(a.id, json({{"full_name", "Member One Renamed"}, {"phone", "+1 (915) 555-0100"}})).photo == "uploads/abc123.png");
    CHECK(svc.get(a.id).fullName == "Member One Renamed" && svc.get(a.id).memberNo == "CUS-00001");
    CHECK(svc.update(b.id, json({{"full_name", "Two"}, {"member_no", "CUS-00001"}})).memberNo == "CUS-00002");  // the number cannot be edited

    CHECK(svc.list("Renamed", "").size() == 1);
    CHECK(svc.list("CUS-0000", "").size() == 4);
    CHECK(svc.list("555-0100", "").size() == 1);
    svc.update(c.id, json({{"full_name", "Test Member Three"}, {"status", "inactive"}}));
    CHECK(svc.list("CUS-0000", "active").size() == 3);
    CHECK(svc.list("CUS-0000", "inactive").size() == 1);

    // history: no transactions yet, then link existing sales to the member
    CHECK(svc.transactions(a.id).empty() && svc.productsUsed(a.id).empty());
    long long done = f.db->scalarInt("SELECT id AS v FROM sales WHERE status = 'completed' ORDER BY id LIMIT 1");
    long long voided = f.db->scalarInt("SELECT id AS v FROM sales WHERE status = 'voided' ORDER BY id LIMIT 1");
    f.db->execute("UPDATE sales SET member_id = ? WHERE id IN (?, ?)", {a.id, done, voided});

    CHECK(svc.transactions(a.id).size() == 2);   // voided ones are listed with their status
    CHECK(svc.get(a.id).transactionCount == 1);  // but only completed ones count
    auto used = svc.productsUsed(a.id);
    CHECK(!used.empty());
    long long expectedQty = f.db->scalarInt("SELECT SUM(quantity) AS v FROM sale_items WHERE sale_id = ?", {done});
    long long qty = 0;
    for (const auto& u : used) qty += u.quantity;
    CHECK(qty == expectedQty);                   // the voided sale is left out
    CHECK(svc.get(a.id).spentCents > 0);
    CHECK(svc.transactions(b.id).empty());       // other members are not mixed in

    // members with transactions cannot be deleted; others can
    CHECK_THROWS(svc.remove(a.id), 409);
    svc.remove(b.id);
    CHECK_THROWS(svc.get(b.id), 404);

    // the stock and company sales figures are untouched by member records
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM products") == 30);

    // restore the shared fixture for the later report tests
    f.db->execute("UPDATE sales SET member_id = NULL WHERE member_id = ?", {a.id});
    svc.remove(a.id);
    svc.remove(c.id);
    svc.remove(svc.list("Four", "").front().id);
    CHECK(svc.list("", "").empty());

    // upload checks: only real pictures are accepted, whatever the file claims to be
    CHECK(uploads::imageExtension("\x89PNG\r\n\x1a\n_____") == ".png");
    CHECK(uploads::imageExtension("\xFF\xD8\xFF\xE0_____") == ".jpg");
    CHECK(uploads::imageExtension("<svg onload=alert(1)>") == "");
    CHECK(uploads::imageExtension("MZ\x90\x00 executable") == "");
    CHECK(uploads::pathOk("uploads/abc.png") && uploads::pathOk(""));
    CHECK(!uploads::pathOk("uploads/../config/database.ini") && !uploads::pathOk("C:\\x.png") && !uploads::pathOk("/etc/passwd"));
    CHECK_THROWS(uploads::saveImage(f.config, ""), 400);
    CHECK_THROWS(uploads::saveImage(f.config, "bm90IGEgcGljdHVyZQ=="  /* "not a picture" */), 400);
}

static void testDailyReport(Fixture& f) {
    std::cout << "daily report\n";
    DailyReportService daily(*f.reportData, *f.sales, *f.settings);
    CHECK_THROWS(daily.build("2026-13-45"), 400);
    DailyReport none = daily.build("1999-01-01");
    CHECK(none.completed == 0 && none.salesCents == 0 && none.collected.empty() && none.items.empty());

    DailyReport today = daily.build("");
    std::string like = util::today() + "%";
    CHECK(today.completed == f.db->scalarInt("SELECT COUNT(*) AS v FROM sales WHERE status = 'completed' AND created_at LIKE ?", {like}));
    CHECK(today.voided == f.db->scalarInt("SELECT COUNT(*) AS v FROM sales WHERE status = 'voided' AND created_at LIKE ?", {like}));
    long long expected = f.db->scalarInt("SELECT CAST(ROUND(COALESCE(SUM(total_amount),0) * 100) AS INTEGER) AS v FROM sales WHERE status = 'completed' AND created_at LIKE ?", {like});
    CHECK(today.salesCents == expected && expected > 0);
    // everything collected today = completed sales of today minus what is still unpaid (voids net to zero)
    CHECK(today.collectedCents == today.salesCents - today.unpaidCents);
    long long items = 0;
    for (const auto& i : today.items) {
        items += i.cents;
        CHECK(i.kind != "member_owned");
    }
    CHECK(items == today.salesCents);

    CsvFile csv = daily.csv("");
    CHECK(csv.filename == "daily-sales-" + util::today() + ".csv");
    CHECK(csv.content.find("Total sales," + util::money(today.salesCents)) != std::string::npos);
    CsvFile pdf = daily.pdf("");
    CHECK(pdf.content.compare(0, 8, "%PDF-1.4") == 0 && pdf.content.find("%%EOF") != std::string::npos);
    CHECK(pdf.content.find("DAILY SALES REPORT") != std::string::npos);
}

static void testStaffReports(Fixture& f) {
    std::cout << "staff report submissions\n";
    CHECK(StaffReportService::fileType("%PDF-1.4 x") == "pdf");
    CHECK(StaffReportService::fileType("a,b\r\n1,2\r\n") == "csv");
    CHECK(StaffReportService::fileType("PK\x03\x04....xl/workbook.xml") == "xlsx");
    CHECK(StaffReportService::fileType("PK\x03\x04....evil.exe") == "");
    CHECK(StaffReportService::fileType("MZ\x90 program, here") == "");
    CHECK(StaffReportService::fileType("<html>,<script></script>") == "");
    CHECK(StaffReportService::fileType("GIF89a......") == "");

    AppConfig config = f.config;
    config.rootDir = (std::filesystem::temp_directory_path() / ("epfr-test-" + util::randomHex(6))).string();
    StaffReportRepository repo(*f.db);
    StaffReportService svc(repo, config);
    AuthUser staff = login(f, "staff2", "Staff@123");
    staff.permissions = {"reports.submit"};  // an earlier test resets the staff role
    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser other = staff;
    other.id = admin.id;

    auto body = [](const std::string& date, const char* data) {
        Json j = Json::object();
        j["report_date"] = date;
        j["data"] = data;
        j["late_reason"] = "Forgot to submit";
        return j;
    };
    const char* csv = "YSxiCjEsMgo=";  // "a,b\n1,2\n"
    StaffReport r = svc.submit(staff, body("2026-01-05", csv));
    CHECK(r.status == "submitted" && r.fileType == "csv" && r.userId == staff.id && r.fileName.size() == 36);
    CHECK(std::filesystem::exists(svc.path(r)));
    CHECK(svc.path(r).find("uploads") == std::string::npos);  // not in the publicly served folder
    CHECK_THROWS(svc.submit(staff, body("2026-01-05", csv)), 409);
    CHECK_THROWS(svc.submit(staff, body("2999-01-01", csv)), 400);
    CHECK_THROWS(svc.submit(staff, body("junk", csv)), 400);
    CHECK_THROWS(svc.submit(staff, body("2026-01-05", "")), 400);
    CHECK_THROWS(svc.submit(staff, body("2026-01-05", "TVqQAAMAAAA=")), 400);  // a program

    CHECK(svc.list(staff).size() == 1 && svc.list(admin).size() == 1);
    CHECK(svc.get(admin, r.id).id == r.id);
    CHECK_THROWS(svc.get(other, r.id), 404);  // somebody else's report
    CHECK(admin.can("reports.review") && admin.can("reports.submit"));

    // 5.3: review, notices, correction and resubmission
    const char* csv2 = "YSxiCjMsNAo=";  // a corrected file
    auto decide = [](const char* text) { return Json::parse(text); };
    CHECK_THROWS(svc.submit(staff, body("2026-01-05", csv2)), 409);  // one is already waiting
    CHECK(svc.notices(admin).at("to_review").integer() == 1);
    CHECK_THROWS(svc.review(staff, r.id, decide(R"({"decision":"approved"})")), 403);
    CHECK_THROWS(svc.review(admin, r.id, decide(R"({"decision":"maybe"})")), 400);
    CHECK_THROWS(svc.review(admin, r.id, decide(R"({"decision":"rejected"})")), 400);  // needs a reason
    CHECK_THROWS(svc.review(admin, 999999, decide(R"({"decision":"approved"})")), 404);
    StaffReport rejected = svc.review(admin, r.id, decide(R"({"decision":"rejected","reason":"Wrong total"})"));
    CHECK(rejected.status == "rejected" && rejected.reviewReason == "Wrong total" && !rejected.reviewerName.empty());
    CHECK_THROWS(svc.review(admin, r.id, decide(R"({"decision":"approved"})")), 409);
    CHECK(svc.notices(staff).at("results").integer() == 1);
    svc.markSeen(staff);
    CHECK(svc.notices(staff).at("results").integer() == 0);

    CHECK_THROWS(svc.submit(staff, body("2026-01-05", csv)), 409);  // the same rejected file is no correction
    long long salesBefore = f.db->scalarInt("SELECT COUNT(*) AS v FROM sales");
    StaffReport fixed = svc.submit(staff, body("2026-01-05", csv2));
    CHECK(fixed.replacesId == r.id && fixed.status == "submitted");
    CHECK(svc.review(admin, fixed.id, decide(R"({"decision":"approved"})")).status == "approved");
    CHECK_THROWS(svc.submit(staff, body("2026-01-05", "eCx5Cg==")), 409);  // already approved
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM sales") == salesBefore);  // reports never create sales

    // late submissions need an explanation; same-day ones do not
    Json noReason = body("2026-01-07", csv);
    noReason["late_reason"] = "";
    CHECK_THROWS(svc.submit(staff, noReason), 400);
    CHECK(svc.submit(staff, body("2026-01-07", csv)).lateReason == "Forgot to submit");
    Json today = body(util::today(), csv);
    today["late_reason"] = "";
    CHECK(svc.submit(staff, today).lateReason.empty());

    StaffReport own = svc.submit(admin, body("2026-01-06", csv));
    CHECK_THROWS(svc.review(admin, own.id, decide(R"({"decision":"approved"})")), 403);  // not your own

    // an Admin's report goes to the Super Admin only; another Admin neither reviews it nor counts it as waiting
    AuthUser root = login(f, "superadmin", "Super@123");
    AuthUser admin2 = admin;
    admin2.id = admin.id + 1000;
    CHECK(own.submitterRole == "admin" && fixed.submitterRole == "staff");
    CHECK_THROWS(svc.review(admin2, own.id, decide(R"({"decision":"approved"})")), 403);
    CHECK(svc.notices(admin2).at("to_review").integer() == 2 && svc.notices(root).at("to_review").integer() == 3);
    CHECK(svc.review(root, own.id, decide(R"({"decision":"approved"})")).status == "approved");

    // the date written inside the file must be the Sales date; files that cannot be read are marked unchecked
    auto b64 = [](const std::string& in) {
        static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        for (size_t i = 0; i < in.size(); i += 3) {
            unsigned v = static_cast<unsigned char>(in[i]) << 16;
            if (i + 1 < in.size()) v |= static_cast<unsigned char>(in[i + 1]) << 8;
            if (i + 2 < in.size()) v |= static_cast<unsigned char>(in[i + 2]);
            out += k[(v >> 18) & 63];
            out += k[(v >> 12) & 63];
            out += i + 1 < in.size() ? k[(v >> 6) & 63] : '=';
            out += i + 2 < in.size() ? k[v & 63] : '=';
        }
        return out;
    };
    auto withFile = [&](const std::string& date, const std::string& content) {
        Json j = Json::object();
        j["report_date"] = date;
        j["data"] = b64(content);
        j["late_reason"] = "Forgot to submit";
        return j;
    };
    auto browserPdf = [](const std::string& text) {  // what the browser's PDF keeps: UTF-16 hex ActualText
        std::string hex = "FEFF";
        const char* d = "0123456789ABCDEF";
        for (unsigned char c : text) { hex += "00"; hex += d[c >> 4]; hex += d[c & 15]; }
        return "%PDF-1.4\n/Span << /ActualText <" + hex + "> >> BDC (xxx) Tj EMC\n%%EOF";
    };
    DailyReportService daily(*f.reportData, *f.sales, *f.settings);
    CHECK(StaffReportService::dateInFile(daily.csv("2026-01-08").content, "csv") == "2026-01-08");  // the real files
    CHECK(StaffReportService::dateInFile(daily.pdf("2026-01-08").content, "pdf") == "2026-01-08");
    CHECK(StaffReportService::dateInFile(browserPdf("Report date: 2026-01-11"), "pdf") == "2026-01-11");
    CHECK(StaffReportService::dateInFile(browserPdf("Report date: 12/15/2026, 2:10 PM"), "pdf").empty());
    CHECK(StaffReportService::dateInFile("a,b\n1,2\n", "csv").empty());
    CHECK(StaffReportService::dateInFile("PK\x03\x04xl/2026-01-08", "xlsx").empty());

    CHECK_THROWS(svc.submit(staff, withFile("2026-01-09", daily.csv("2026-01-08").content)), 400);  // date differs
    CHECK_THROWS(svc.submit(staff, withFile("2026-01-09", daily.pdf("2026-01-08").content)), 400);
    CHECK_THROWS(svc.submit(staff, withFile("2026-01-09", browserPdf("Report date: 2026-01-11"))), 400);
    CHECK(svc.list(staff).size() == 4);  // none of those was saved
    CHECK(svc.submit(staff, withFile("2026-01-08", daily.csv("2026-01-08").content)).dateCheck == "matched");
    CHECK(svc.submit(staff, withFile("2026-01-11", browserPdf("Report date: 2026-01-11"))).dateCheck == "matched");
    CHECK(svc.submit(staff, withFile("2026-01-12", "x,y\n1,2\n")).dateCheck == "unchecked");  // cannot be read: not refused

    std::error_code ignored;
    std::filesystem::remove_all(config.rootDir, ignored);
}

static void testChat(Fixture& f) {
    std::cout << "chat\n";
    ChatRepository repo(*f.db);
    ChatService chat(repo, f.config);
    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser staff = login(f, "staff2", "Staff@123");
    AuthUser root = login(f, "superadmin", "Super@123");
    auto msg = [](long long to, const std::string& text) {
        Json j = Json::object();
        j["to"] = to;
        j["body"] = text;
        return j;
    };
    CHECK_THROWS(chat.send(staff, msg(admin.id, "")), 400);
    CHECK_THROWS(chat.send(staff, msg(admin.id, std::string(1001, 'x'))), 400);
    CHECK_THROWS(chat.send(staff, msg(staff.id, "me")), 400);
    CHECK_THROWS(chat.send(staff, msg(999999, "nobody")), 404);
    long long first = chat.send(staff, msg(admin.id, "Hello admin"));
    chat.send(staff, msg(admin.id, "Second"));
    CHECK(chat.unread(admin) == 2 && chat.unread(staff) == 0);
    CHECK(chat.read(root, staff.id, 0).empty());  // a third user cannot see it, not even Super Admin
    CHECK(chat.read(root, admin.id, 0).empty() && chat.unread(root) == 0);
    auto seen = chat.read(admin, staff.id, 0);
    CHECK(seen.size() == 2 && seen[0].body == "Hello admin" && seen[0].senderId == staff.id);
    CHECK(chat.unread(admin) == 0);
    CHECK(chat.read(admin, staff.id, first).size() == 1);  // only what is newer
    chat.send(root, msg(0, "To everyone"));
    CHECK(chat.unread(admin) == 1 && chat.unread(staff) == 1 && chat.unread(root) == 0);
    CHECK(chat.read(staff, 0, 0).size() == 1 && chat.unread(staff) == 0);
    auto list = chat.conversations(admin);
    CHECK(list.front().name == "Everyone" && list.front().lastBody == "To everyone");

    // seen, editing, pictures
    CHECK(chat.readers(staff, admin.id).size() == 1 && chat.readers(staff, admin.id)[0].lastReadId > first);
    CHECK_THROWS(chat.edit(admin, first, msg(0, "not yours")), 404);
    chat.edit(staff, first, msg(0, "Hello admin, corrected"));
    CHECK(repo.findById(first)->body == "Hello admin, corrected" && repo.findById(first)->editCount == 1);
    // the sender sees whether the edit was seen: the reader's seen time moves forward when they open the chat again
    f.db->execute("UPDATE chat_reads SET read_at = '2000-01-01 00:00:00' WHERE user_id = ? AND peer_id = ?", {admin.id, staff.id});
    CHECK(chat.readers(staff, admin.id)[0].readAt == "2000-01-01 00:00:00");
    chat.read(staff, admin.id, 0);  // the sender looking does not count as the reader seeing it
    CHECK(chat.readers(staff, admin.id)[0].readAt == "2000-01-01 00:00:00");
    chat.read(admin, staff.id, 0);
    CHECK(chat.readers(staff, admin.id)[0].readAt > "2000-01-01 00:00:00");
    // opening the chat again with nothing new still moves the time: the other side sees the latest look
    f.db->execute("UPDATE chat_reads SET read_at = '2000-01-01 00:00:00' WHERE user_id = ? AND peer_id = ?", {admin.id, staff.id});
    chat.read(admin, staff.id, 0);
    CHECK(chat.readers(staff, admin.id)[0].readAt > "2000-01-01 00:00:00");
    CHECK_THROWS(chat.edit(staff, first, msg(0, "")), 400);
    for (int i = 0; i < 4; ++i) chat.edit(staff, first, msg(0, "again"));
    CHECK_THROWS(chat.edit(staff, first, msg(0, "sixth")), 409);
    f.db->execute("UPDATE chat_messages SET edit_count = 0, created_at = '2000-01-01 00:00:00' WHERE id = ?", {first});
    CHECK_THROWS(chat.edit(staff, first, msg(0, "too old")), 409);
    AppConfig picConfig = f.config;
    picConfig.rootDir = (std::filesystem::temp_directory_path() / ("epfr-chat-" + util::randomHex(6))).string();
    ChatService pics(repo, picConfig);
    Json pic = msg(admin.id, "");
    auto list3 = [](const char* data, int n) {
        Json a = Json::array();
        for (int i = 0; i < n; ++i) a.push(Json(data));
        return a;
    };
    const char* png = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJ";  // a PNG header and more
    pic["images"] = list3(png, 4);
    CHECK_THROWS(pics.send(staff, pic), 400);  // more than three
    pic["images"] = list3(png, 3);
    long long picId = pics.send(staff, pic);
    CHECK(std::filesystem::exists(pics.imagePath(admin, picId, 2)));
    CHECK_THROWS(pics.imagePath(admin, picId, 3), 404);
    CHECK_THROWS(pics.imagePath(root, picId), 404);  // not part of that conversation
    CHECK_THROWS(pics.edit(staff, picId, msg(0, "x")), 409);  // a picture without text
    pic["images"] = list3("bm90IGEgcGljdHVyZQ==", 1);
    CHECK_THROWS(pics.send(staff, pic), 400);
    CHECK(pics.profile(staff.id).name == staff.fullName);
    CHECK_THROWS(pics.profile(999999), 404);
    std::error_code ignored;
    std::filesystem::remove_all(picConfig.rootDir, ignored);

    // adjustment G: the lock handed to login is held again afterwards, also after a failure
    std::mutex m;
    m.lock();
    CHECK(f.auth->login("admin", "Admin@123", &m).username == "admin");
    CHECK_THROWS(f.auth->login("admin", "wrong-password", &m), 401);
    CHECK(!m.try_lock());
    m.unlock();

    SessionStore absolute(60, 0), idle(0);
    CHECK(!absolute.lookup(absolute.create(1)));
    CHECK(!idle.lookup(idle.create(1)));
    SessionStore sessions(60);
    std::string token = sessions.create(1);
    auto other = sessions.create(1);
    auto unrelated = sessions.create(2);
    sessions.revoke(1, token);
    CHECK(!sessions.lookup(other) && sessions.lookup(unrelated));
    sessions.revoke(2);
    CHECK(!sessions.lookup(unrelated));
    CHECK(sessions.lookup(token, false).has_value() && sessions.lookup(token).has_value());
}

static void testNotificationsAndProfiles(Fixture& f) {
    std::cout << "notifications, chat options, profiles\n";
    NotificationRepository notes(*f.db);
    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser staff = login(f, "staff2", "Staff@123");
    AuthUser root = login(f, "superadmin", "Super@123");
    f.db->execute("DELETE FROM notifications");

    // role based: only holders of the permission, never the one who did it
    notes.addForPermission("reports.review", admin.id, "report", "x submitted", "#/submissions");
    CHECK(notes.unread(root.id) == 1 && notes.unread(admin.id) == 0 && notes.unread(staff.id) == 0);
    notes.stockChanged(1, "Item", 10, 8, 5);  // still above the minimum
    CHECK(notes.unread(admin.id) == 0);
    notes.stockChanged(1, "Item", 6, 4, 5);
    notes.stockChanged(1, "Item", 4, 3, 5);  // already low, no repeat
    CHECK(notes.unread(admin.id) == 1 && notes.unread(staff.id) == 0);
    notes.add(staff.id, "overdue", "Overdue", "#/rentals", "overdue:1");
    notes.add(staff.id, "overdue", "Overdue", "#/rentals", "overdue:1");
    CHECK(notes.list(staff.id).size() == 1);
    long long mine = notes.list(staff.id)[0].id;
    CHECK(!notes.markRead(admin.id, mine) && notes.unread(staff.id) == 1);  // not someone else's
    CHECK(notes.markRead(staff.id, mine) && notes.unread(staff.id) == 0 && notes.list(staff.id)[0].read);
    notes.markAllRead(admin.id);
    CHECK(notes.unread(admin.id) == 0);

    // chat list: newest on top, pinned above it, mark read / unread
    ChatRepository repo(*f.db);
    ChatService chat(repo, f.config);
    auto json = [](const std::string& text) { return Json::parse(text); };
    chat.send(root, json(R"({"to":)" + std::to_string(staff.id) + R"(,"body":"newest"})"));
    CHECK(chat.conversations(staff).front().id == root.id);
    chat.setState(staff, json(R"({"with":0,"action":"pin"})"));
    CHECK(chat.conversations(staff).front().id == 0 && chat.conversations(staff).front().pinned);
    chat.setState(staff, json(R"({"with":)" + std::to_string(root.id) + R"(,"action":"read"})"));
    long long before = chat.unread(staff);
    chat.setState(staff, json(R"({"with":)" + std::to_string(root.id) + R"(,"action":"unread"})"));
    CHECK(chat.unread(staff) == before + 1);
    CHECK_THROWS(chat.setState(staff, json(R"({"with":0,"action":"delete"})")), 400);

    // nicknames and the group
    auto nick = [](long long with, long long user, const std::string& name) {
        Json j = Json::object();
        j["with"] = with;
        j["user_id"] = user;
        j["nickname"] = name;
        return j;
    };
    chat.setNickname(staff, nick(root.id, root.id, "Boss"));
    auto seenAs = [&](const AuthUser& who, long long id) {
        for (const auto& c : chat.conversations(who))
            if (c.id == id) return c.name;
        return std::string();
    };
    CHECK(seenAs(staff, root.id) == "Boss");
    CHECK(seenAs(admin, root.id) != "Boss");  // only in that conversation
    chat.setNickname(staff, nick(0, staff.id, "JC"));
    auto groupMessages = chat.read(admin, 0, 0);
    bool nicked = false;
    for (const auto& m : groupMessages)
        if (m.senderId == staff.id) nicked = m.senderName == "JC";
    CHECK(nicked);
    CHECK_THROWS(chat.setNickname(staff, nick(root.id, admin.id, "x")), 404);  // not in that chat
    CHECK_THROWS(chat.setNickname(staff, nick(0, staff.id, std::string(41, 'x'))), 400);
    chat.setNickname(staff, nick(root.id, root.id, ""));
    CHECK(seenAs(staff, root.id) != "Boss");
    chat.updateGroup(admin, json(R"({"name":"Range Team"})"));
    CHECK(seenAs(staff, 0) == "Range Team");
    CHECK_THROWS(chat.updateGroup(admin, json(R"({"name":""})")), 400);
    CHECK_THROWS(chat.updateGroup(admin, json(R"({"photo":"bm90IGEgcGljdHVyZQ=="})")), 400);
    CHECK(chat.participants(staff, root.id).size() == 2 && chat.participants(staff, 0).size() >= 3);

    // user-made groups, pinned messages, search and photos
    Json make = Json::object();
    make["name"] = "Cashiers";
    Json who = Json::array();
    who.push(Json(staff.id));
    make["members"] = who;
    long long group = chat.createGroup(admin, make);
    CHECK(group < 0);
    chat.send(staff, json(R"({"to":)" + std::to_string(group) + R"(,"body":"group secret word"})"));
    CHECK(chat.read(admin, group, 0).back().body == "group secret word");
    CHECK_THROWS(chat.read(root, group, 0), 404);  // not a member, not even Super Admin
    CHECK_THROWS(chat.send(root, json(R"({"to":)" + std::to_string(group) + R"(,"body":"x"})")), 404);
    bool leaked = false;
    for (const auto& m : chat.read(root, 0, 0))
        if (m.body == "group secret word") leaked = true;
    CHECK(!leaked);
    make["members"] = Json::array();
    CHECK_THROWS(chat.createGroup(admin, make), 400);
    auto found = chat.search(admin, group, "secret");
    CHECK(found.size() == 1 && chat.search(admin, 0, "secret word").empty());
    CHECK_THROWS(chat.search(admin, group, "s"), 400);
    Json pin = Json::object();
    pin["message_id"] = found[0].id;
    pin["pinned"] = true;
    CHECK_THROWS(chat.pinMessage(root, pin), 404);
    chat.pinMessage(admin, pin);
    CHECK(chat.pinnedMessages(staff, group).size() == 1 && chat.photos(staff, group).empty());
    CHECK(!chat.canRemoveMembers(staff, group) && chat.canRemoveMembers(admin, group));
    chat.setMembership(staff, json(R"({"with":)" + std::to_string(group) + R"(,"user_id":)" + std::to_string(root.id) + R"(,"member":true})"));
    CHECK(chat.participants(root, group).size() == 3);
    chat.updateGroup(staff, json(R"({"with":)" + std::to_string(group) + R"(,"name":"Front desk"})"));
    bool renamed = false;
    for (const auto& c : chat.conversations(root))
        if (c.id == group) renamed = c.name == "Front desk";
    CHECK(renamed);

    // reply, forward, remove for me / everyone, leave
    {
        auto send = [&](const AuthUser& who, const std::string& rest) { return chat.send(who, json("{" + rest + "}")); };
        long long a = send(admin, R"("to":)" + std::to_string(group) + R"(,"body":"original")");
        long long b = send(staff, R"("to":)" + std::to_string(group) + R"(,"body":"answer","reply_to":)" + std::to_string(a));
        CHECK(repo.findById(b)->replyTo == a && repo.findById(b)->replyBody == "original");
        CHECK_THROWS(send(staff, R"("to":0,"body":"x","reply_to":)" + std::to_string(a)), 400);  // other conversation
        auto act = [&](long long id, const char* scope) {
            Json j = Json::object();
            j["message_id"] = id;
            j["scope"] = scope;
            return j;
        };
        CHECK_THROWS(chat.removeMessage(staff, act(a, "everyone")), 403);
        chat.removeMessage(staff, act(a, "me"));
        auto has = [&](const AuthUser& who, long long id) {
            for (const auto& m : chat.read(who, group, 0))
                if (m.id == id) return true;
            return false;
        };
        CHECK(!has(staff, a) && has(admin, a));
        chat.removeMessage(admin, act(a, "everyone"));
        CHECK(repo.findById(a)->removed && repo.findById(a)->body.empty());
        CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM chat_messages WHERE id = ? AND body = 'original'", {a}) == 1);
        CHECK(repo.findById(b)->replyBody == "Message removed");
        Json fwd = Json::object();
        fwd["message_id"] = b;
        fwd["to"] = admin.id;
        CHECK(repo.findById(chat.forward(staff, fwd))->forwarded);
        fwd["message_id"] = a;
        CHECK_THROWS(chat.forward(admin, fwd), 404);  // removed messages cannot be forwarded
        CHECK_THROWS(chat.leave(staff, json(R"({"with":)" + std::to_string(admin.id) + "}")), 400);
        chat.leave(staff, json(R"({"with":)" + std::to_string(group) + "}"));
        CHECK_THROWS(chat.read(staff, group, 0), 404);
    }

    // system lines, membership and presence
    auto last = chat.read(staff, 0, 0).back();
    CHECK(last.system && !chat.canEdit(admin, last));
    auto member = [](long long user, bool in) {
        Json j = Json::object();
        j["user_id"] = user;
        j["member"] = in;
        return j;
    };
    CHECK(chat.outsideGroup(admin).empty());
    CHECK_THROWS(chat.setMembership(staff, member(root.id, false)), 403);  // staff cannot remove
    CHECK_THROWS(chat.setMembership(admin, member(admin.id, false)), 400);
    chat.setMembership(admin, member(staff.id, false));
    CHECK_THROWS(chat.read(staff, 0, 0), 403);
    CHECK_THROWS(chat.send(staff, json(R"({"to":0,"body":"x"})")), 403);
    bool listed = false;
    for (const auto& c : chat.conversations(staff))
        if (c.id == 0) listed = true;
    CHECK(!listed && chat.outsideGroup(admin).size() == 1);
    chat.setMembership(admin, member(staff.id, true));
    CHECK(chat.read(staff, 0, 0).back().body.find("added ") == 0);

    repo.touch(staff.id, util::nowTimestamp());
    CHECK(chat.profile(staff.id).online);
    auto lastSeen = chat.profile(staff.id).lastSeen;
    repo.touch(staff.id, "2000-01-01 00:00:00");
    CHECK(chat.profile(staff.id).lastSeen == lastSeen);
    repo.signedOut(staff.id, util::nowTimestamp());
    CHECK(!chat.profile(staff.id).online && !chat.profile(staff.id).lastSeen.empty());
    repo.touch(staff.id, "2000-01-01 00:00:00");
    CHECK(!chat.profile(staff.id).online);

    // seen time and the sign-in record
    CHECK(chat.readers(staff, root.id).empty() || !chat.readers(staff, root.id)[0].readAt.empty());
    chat.read(root, staff.id, 0);
    CHECK(!chat.readers(staff, root.id).empty() && !chat.readers(staff, root.id)[0].readAt.empty());
    ActivityRepository activity(*f.db);
    activity.log(staff.id, "in");
    activity.log(staff.id, "out");
    AccountRecord rec = activity.record(staff.id);
    CHECK(rec.username == "staff2" && rec.attendance.size() == 1 && rec.attendance[0].signIns == 1);
    CHECK(!rec.attendance[0].firstIn.empty() && !rec.attendance[0].lastOut.empty() && !activity.joinedAt(staff.id).empty());
    CHECK(!rec.recent.empty() && rec.recent.size() <= 30);
    for (size_t i = 1; i < rec.recent.size(); ++i) CHECK(rec.recent[i - 1].at >= rec.recent[i].at);
    CHECK(rec.sales > 0 && root.can("users.records") && !admin.can("users.records") && !staff.can("users.records"));

    // profile
    chat.updateOwnProfile(staff, json(R"({"full_name":"Jamie Cruz","email":"jamie@example.test","description":"Counter"})"));
    CHECK(chat.profile(staff.id).description == "Counter");
    CHECK_THROWS(chat.updateOwnProfile(staff, json(R"({"full_name":""})")), 400);
    CHECK_THROWS(chat.updateOwnProfile(staff, json(R"({"full_name":"A","email":"bad"})")), 400);
}

static void testCalendar(Fixture& f) {
    std::cout << "sales calendar\n";
    DailyReportService daily(*f.reportData, *f.sales, *f.settings);
    CHECK_THROWS(daily.calendar("2026-13"), 400);
    CHECK_THROWS(daily.calendar("26-11"), 400);
    CHECK_THROWS(daily.calendar("2026-1-1"), 400);
    CHECK_THROWS(daily.calendarPdf("2026-13"), 400);
    CsvFile calPdf = daily.calendarPdf("2026-12");
    CHECK(calPdf.content.rfind("%PDF-", 0) == 0 && calPdf.filename == "sales-calendar-2026-12.pdf");
    CHECK(daily.calendarPdf("").content.rfind("%PDF-", 0) == 0);

    // every month of the history must match the sales table exactly
    bool allMatch = true;
    long long seenMonths = 0;
    for (std::string first = "2026-08-01"; first <= util::today(); first = util::addMonths(first, 1)) {
        std::string month = first.substr(0, 7);
        Json c = daily.calendar(month);
        std::string like = month + "%";
        long long cents = f.db->scalarInt("SELECT CAST(ROUND(COALESCE(SUM(total_amount), 0) * 100) AS INTEGER) AS v FROM sales WHERE status = 'completed' AND created_at LIKE ?", {like});
        long long count = f.db->scalarInt("SELECT COUNT(*) AS v FROM sales WHERE status = 'completed' AND created_at LIKE ?", {like});
        long long sumCents = 0, sumCount = 0;
        for (size_t i = 0; i < c.at("days").size(); ++i) {
            sumCents += util::toCents(c.at("days").at(i).at("total").number());
            sumCount += c.at("days").at(i).at("count").integer();
        }
        if (util::toCents(c.at("month").at("total").number()) != cents || c.at("month").at("count").integer() != count ||
            sumCents != cents || sumCount != count)
            allMatch = false;
        ++seenMonths;
    }
    CHECK(allMatch && seenMonths >= 4);

    // a day matches its transactions; voided sales are left out
    Json now = daily.calendar("");
    CHECK(now.at("today").str() == util::today());
    CHECK(now.has("to_date") && now.at("to_date").at("to").str() == util::today());
    CHECK(now.at("to_date").at("total").number() == now.at("month").at("total").number());
    std::string day = f.db->queryOne("SELECT SUBSTR(created_at, 1, 10) AS d FROM sales WHERE status = 'completed' ORDER BY id DESC LIMIT 1")->str("d");
    Json d = daily.calendar(day.substr(0, 7));
    long long onThatDay = f.db->scalarInt("SELECT COUNT(*) AS v FROM sales WHERE status = 'completed' AND SUBSTR(created_at, 1, 10) = ?", {day});
    long long listed = 0;
    for (size_t i = 0; i < d.at("days").size(); ++i)
        if (d.at("days").at(i).at("date").str() == day) listed = d.at("days").at(i).at("count").integer();
    CHECK(listed == onThatDay && onThatDay > 0);

    {
        CsvFile named = daily.historyPdf({}, "all", "SALES CALENDAR - DECEMBER 2026");
        CHECK(named.content.find("SALES CALENDAR - DECEMBER 2026") != std::string::npos && named.content.compare(0, 5, "%PDF-") == 0);
        CHECK(daily.historyPdf({}, "all").content.find("SALES HISTORY") != std::string::npos);
    }

    // the previous month is the whole month before; a past month has no month-to-date
    CHECK(now.at("previous").at("to").str() == util::addDays(util::monthStart(util::today()), -1));
    Json old = daily.calendar("2026-09");
    CHECK(!old.has("to_date") && old.at("previous").at("month").str() == "2026-08");
    CHECK(daily.calendar("2026-12").at("previous").at("month").str() == "2026-11");
    CHECK(daily.calendar("2027-01").at("previous").at("month").str() == "2026-12");  // across the new year
    Json empty = daily.calendar("1999-01");
    CHECK(empty.at("days").size() == 0 && empty.at("month").at("count").integer() == 0);
}

static void testRecycleBin(Fixture& f) {
    std::cout << "recycle bin, category pictures, password before delete\n";
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM schema_migrations WHERE version = '021'") == 1);
    AuthUser admin = login(f, "admin", "Admin@123");
    AuthUser staff = login(f, "staff2", "Staff@123");
    CHECK(admin.can("recycle.manage") && !staff.can("recycle.manage"));

    // password check: right, wrong, empty, and the one-minute lock after five mistakes
    f.auth->confirmPassword(admin.id, "Admin@123");
    CHECK_THROWS(f.auth->confirmPassword(admin.id, "wrong"), 400);
    CHECK_THROWS(f.auth->confirmPassword(admin.id, ""), 400);
    for (int i = 0; i < 4; ++i) CHECK_THROWS(f.auth->confirmPassword(admin.id, "wrong"), 400);
    CHECK_THROWS(f.auth->confirmPassword(admin.id, "Admin@123"), 400);  // locked, even with the right password

    // a category with a picture; bad paths are refused; the picture survives an edit that does not mention it
    CatalogService cs(*f.catalog);
    Json cat = Json::object();
    cat["name"] = "Bin Test Category";
    cat["image"] = "../etc/passwd";
    CHECK_THROWS(cs.createCategory(cat), 400);
    cat["image"] = "uploads/bin-test.png";
    Category c = cs.createCategory(cat);
    CHECK(c.image == "uploads/bin-test.png");
    Json edit = Json::object();
    edit["name"] = "Bin Test Category";
    CHECK(cs.updateCategory(c.id, edit).image == "uploads/bin-test.png");

    // deleting puts it in the bin, restoring brings back the same id and picture
    RecycleBin bin(*f.db);
    long long before = static_cast<long long>(bin.list().size());
    cs.deleteCategory(c.id, admin.id);
    CHECK(!f.catalog->categoryById(c.id));
    auto items = bin.list();
    CHECK(static_cast<long long>(items.size()) == before + 1 && items.front().entity == "category" && items.front().label == "Bin Test Category");
    CHECK(items.front().deletedBy == admin.fullName);
    long long binId = items.front().id;
    bin.restore(binId);
    auto back = f.catalog->categoryById(c.id);
    CHECK(back && back->image == "uploads/bin-test.png");
    CHECK(static_cast<long long>(bin.list().size()) == before);
    CHECK_THROWS(bin.restore(binId), 404);  // already restored

    // a restore is refused while another record uses the name
    cs.deleteCategory(c.id, admin.id);
    Json same = Json::object();
    same["name"] = "Bin Test Category";
    Category other = cs.createCategory(same);
    CHECK_THROWS(bin.restore(bin.list().front().id), 409);
    CHECK(f.catalog->categoryById(other.id).has_value());
    cs.deleteCategory(other.id, admin.id);
    bin.purge(bin.list().front().id);  // the second copy, deleted for good
    bin.restore(bin.list().front().id);  // the first copy
    CHECK(f.catalog->categoryById(c.id).has_value());

    // a product: its stock history comes back with it, and it needs its category
    Json body = Json::object();
    body["name"] = "Bin Test Product";
    body["sku"] = "bin-001";
    body["category_id"] = c.id;
    body["purchase_price"] = 1.0;
    body["selling_price"] = 2.0;
    body["min_stock"] = 1;
    body["unit"] = "pc";
    body["quantity"] = 7;
    Product p = f.inventory->create(admin, body);
    CHECK(f.inventory->remove(admin, p.id));
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM inventory_movements WHERE product_id = ?", {p.id}) == 0);
    long long productBin = bin.list().front().id;
    CHECK(bin.list().front().entity == "product" && bin.list().front().detail == "BIN-001");
    cs.deleteCategory(c.id, admin.id);
    CHECK_THROWS(bin.restore(productBin), 409);  // its category is in the bin
    CHECK(!f.products->findById(p.id));
    bin.restore(bin.list().front().id);  // the category
    bin.restore(productBin);
    auto restored = f.products->findById(p.id);
    CHECK(restored && restored->quantity == 7 && restored->sku == "BIN-001");
    CHECK(f.db->scalarInt("SELECT COUNT(*) AS v FROM inventory_movements WHERE product_id = ?", {p.id}) == 1);

    // a product that was sold is archived, not deleted, and does not go to the bin
    auto sold = f.db->queryOne("SELECT product_id FROM sale_items LIMIT 1");
    long long inBin = static_cast<long long>(bin.list().size());
    CHECK(!f.inventory->remove(admin, sold->i64("product_id")));
    CHECK(static_cast<long long>(bin.list().size()) == inBin);

    // supplier and member
    Json sup = Json::object();
    sup["name"] = "Bin Test Supplier";
    Supplier s = cs.createSupplier(sup);
    cs.deleteSupplier(s.id, admin.id);
    CHECK(bin.list().front().entity == "supplier");
    bin.restore(bin.list().front().id);
    CHECK(cs.supplier(s.id).name == "Bin Test Supplier");

    // supplier picture: saved, kept when an edit leaves it out, removed when sent empty, bad paths refused
    Json withPic = Json::object();
    withPic["name"] = "Picture Supplier";
    withPic["photo"] = "uploads/logo.png";
    Supplier ps = cs.createSupplier(withPic);
    CHECK(ps.photo == "uploads/logo.png");
    Json noPic = Json::object();
    noPic["name"] = "Picture Supplier";
    CHECK(cs.updateSupplier(ps.id, noPic).photo == "uploads/logo.png");
    noPic["photo"] = "";
    CHECK(cs.updateSupplier(ps.id, noPic).photo.empty());
    noPic["photo"] = "../secret.png";
    CHECK_THROWS(cs.updateSupplier(ps.id, noPic), 400);
    MemberRepository mrepo(*f.db);
    MemberService msvc(mrepo, *f.sales);
    Json mem = Json::object();
    mem["full_name"] = "Bin Test Member";
    mem["phone"] = std::string("0917 000 0000");
    mem["id_type"] = std::string("Passport");
    mem["id_number"] = std::string("P-0002");
    Member m = msvc.create(admin.id, mem);
    msvc.remove(m.id, admin.id);
    CHECK(bin.list().front().entity == "member" && bin.list().front().detail == m.memberNo);
    bin.restore(bin.list().front().id);
    CHECK(msvc.get(m.id).fullName == "Bin Test Member");

    // the kind of record decides who may handle it; unknown kinds are refused
    CHECK(RecycleBin::permissionFor("user") == "users.manage" && RecycleBin::permissionFor("product") == "inventory.manage");
    CHECK_THROWS(RecycleBin::permissionFor("sales"), 400);
    CHECK_THROWS(bin.purge(999999), 404);

    // contact number of a user, and the PDF of any list on the screen
    Json nu = Json::object();
    nu["username"] = "phoneuser";
    nu["full_name"] = "Phone User";
    nu["password"] = "Password1";
    nu["role"] = "staff";
    nu["phone"] = "call me";
    CHECK_THROWS(f.userService->create(admin, nu), 400);
    nu["phone"] = "+63 917 000 0000";
    User pu = f.userService->create(admin, nu);
    CHECK(pu.phone == "+63 917 000 0000");
    Json edit2 = Json::object();
    edit2["full_name"] = "Phone User";
    CHECK(f.userService->update(admin, pu.id, edit2).phone == "+63 917 000 0000");  // an edit that does not mention it keeps it

    DailyReportService dr(*f.reportData, *f.sales, *f.settings);
    Json table = Json::parse(R"({"title":"Top-selling products","columns":["Product","Units","Revenue"],"rows":[["Pistol 9mm","3","P 30.00"],["Ear plugs","10","P 59.90"]]})");
    CHECK(dr.tablePdf(table).content.rfind("%PDF-", 0) == 0);
    CHECK_THROWS(dr.tablePdf(Json::parse(R"({"title":"x","columns":[],"rows":[]})")), 400);
    CHECK_THROWS(dr.tablePdf(Json::parse(R"({"title":"x","columns":["a"],"rows":[5]})")), 400);
}

static void testPasswordPin(Fixture& f) {
    std::cout << "4-digit PIN and hash-only passwords\n";
    std::string plain;
    const std::string k(32, 'k');
    std::string sealed = crypto::sealSecret(k, "user:1", "a fictional secret longer than one 32 byte block");
    CHECK(sealed.find("fictional") == std::string::npos);
    CHECK(sealed != crypto::sealSecret(k, "user:1", "a fictional secret longer than one 32 byte block"));
    CHECK(crypto::openSecret(k, "user:1", sealed, plain) && plain == "a fictional secret longer than one 32 byte block");
    CHECK(!crypto::openSecret(k, "user:2", sealed, plain));
    CHECK(!crypto::openSecret(std::string(32, 'x'), "user:1", sealed, plain));
    CHECK(!crypto::openSecret(k, "user:1", "v1$00$00$00", plain));

    AppConfig config = f.config;
    config.rootDir = (std::filesystem::temp_directory_path() / ("epfr-pin-" + util::randomHex(6))).string();
    NotificationRepository notes(*f.db);
    CredentialService cred(*f.users, notes, *f.auth, config);
    AuthUser staff = login(f, "staff2", "Staff@123");
    auto reminders = [&] {
        return f.db->scalarInt("SELECT COUNT(*) AS v FROM notifications WHERE user_id = ? AND kind = 'security' AND read_at IS NULL",
                               {staff.id});
    };

    CHECK(!cred.hasPin(staff.id));
    CHECK_THROWS(cred.confirmPin(staff.id, "1234"), 400);  // no PIN yet
    cred.signedIn(staff.id);
    cred.signedIn(staff.id);
    CHECK(reminders() == 1 && f.users->sealedPassword(staff.id).empty());
    CHECK(f.users->sealedPassword(staff.id).find("Staff@123") == std::string::npos);

    CHECK_THROWS(cred.setPin(staff.id, "Staff@123", "123"), 400);
    CHECK_THROWS(cred.setPin(staff.id, "Staff@123", "12a4"), 400);
    CHECK_THROWS(cred.setPin(staff.id, "Staff@123", "12345"), 400);
    CHECK_THROWS(cred.setPin(staff.id, "wrong", "1234"), 400);
    CHECK(!cred.hasPin(staff.id));
    cred.setPin(staff.id, "Staff@123", "1234");
    CHECK(cred.hasPin(staff.id) && reminders() == 0 && f.users->pinHash(staff.id).find("1234") == std::string::npos);
    cred.signedIn(staff.id);
    CHECK(reminders() == 0);
    cred.confirmPin(staff.id, "1234");

    // four wrong ones then the right one starts the count again
    for (int i = 0; i < 4; ++i) CHECK_THROWS(cred.confirmPin(staff.id, "0000"), 400);
    cred.confirmPin(staff.id, "1234");
    for (int i = 0; i < 5; ++i) CHECK_THROWS(cred.confirmPin(staff.id, "0000"), 400);
    CHECK(!cred.hasPin(staff.id));
    CHECK_THROWS(cred.confirmPin(staff.id, "1234"), 400);

    cred.setPin(staff.id, "Staff@123", "4321");
    f.userService->changeOwnPassword(staff, "Staff@123", "Changed@456");
    CHECK(f.users->sealedPassword(staff.id).empty());

    // the PIN that confirms a delete: right, wrong, empty, no PIN, and removal after five mistakes in a row
    cred.confirmPin(staff.id, "4321");
    CHECK_THROWS(cred.confirmPin(staff.id, "0000"), 400);
    CHECK_THROWS(cred.confirmPin(staff.id, ""), 400);
    for (int i = 0; i < 3; ++i) CHECK_THROWS(cred.confirmPin(staff.id, "0000"), 400);
    cred.confirmPin(staff.id, "4321");  // four mistakes, then the right one: the count starts again
    for (int i = 0; i < 5; ++i) CHECK_THROWS(cred.confirmPin(staff.id, "0000"), 400);
    CHECK(!cred.hasPin(staff.id));
    CHECK_THROWS(cred.confirmPin(staff.id, "4321"), 400);  // removed PIN: set a new one first
    cred.setPin(staff.id, "Changed@456", "4321");

    cred.forget(staff.id);  // an administrator reset
    CHECK(!cred.hasPin(staff.id));
    f.userService->changeOwnPassword(staff, "Changed@456", "Staff@123");

    std::error_code ignored;
    std::filesystem::remove_all(config.rootDir, ignored);
}

int main() {
    try {
        testCrypto();
        testJsonAndDates();
        Fixture f;
        testPrivateImages();
        testSeedConsistency(f);
        testAuthAndRoles(f);
        testInventory(f);
        testMigrationsAndSubcategories(f);
        testMembers(f);
        testSales(f);
        testReportsAndExports(f);
        testDailyReport(f);
        testStaffReports(f);
        testCalendar(f);
        testChat(f);
        testNotificationsAndProfiles(f);
        testRecycleBin(f);
        testPasswordPin(f);
    } catch (const std::exception& e) {
        std::cout << "  EXCEPTION: " << e.what() << "\n";
        ++g_failed;
    }
    std::cout << "\n" << g_checks << " checks, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
