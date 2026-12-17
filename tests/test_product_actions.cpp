#include <doctest/doctest.h>

#include "FakeProductRepository.h"
#include "desktop/ProductActions.h"

namespace
{
    struct Fixture
    {
        FakeProductRepository repo;
        ProductService service{repo};
        MessageHandler handler;

        Fixture()
        {
            registerProductActions(handler, [this]() -> ProductService&
                                   { return service; });
        }

        json::Value call(const std::string& request)
        {
            auto v = json::parse(handler.handle(request));
            REQUIRE(v);
            return *v;
        }
    };

    bool ok(const json::Value& r)
    {
        const json::Value* v = r.find("ok");
        return v && v->boolean;
    }

    const char* kCreate =
        R"({"id":"1","action":"create_product","data":{)"
        R"("sku":"CHR-001","name":"Office Chair","unitPrice":"2500.00",)"
        R"("quantity":5,"reorderLevel":2,"categoryId":1}})";
}

TEST_CASE("create_product then get_products round-trips through the service")
{
    Fixture f;

    auto created = f.call(kCreate);
    REQUIRE(ok(created));
    const json::Value* product = created.find("data");
    REQUIRE(product);
    CHECK(product->find("id")->number == 1);
    CHECK(product->getString("unitPrice") == "2500.00"); // string, not float
    CHECK(product->getString("categoryName") == "Furniture");

    auto list = f.call(R"({"id":"2","action":"get_products"})");
    REQUIRE(ok(list));
    const json::Value* products = list.find("data")->find("products");
    REQUIRE(products);
    REQUIRE(products->array.size() == 1);
    CHECK(products->array[0].getString("sku") == "CHR-001");
}

TEST_CASE("create_product reports validation errors to JavaScript")
{
    Fixture f;

    auto r = f.call(R"({"id":"1","action":"create_product","data":{)"
                    R"("sku":"","name":"x","unitPrice":"1.00"}})");
    CHECK_FALSE(ok(r));
    CHECK(r.getString("error") == "Product SKU is required.");
    CHECK(f.repo.createCalls == 0);
}

TEST_CASE("ammunition details round-trip through product actions")
{
    Fixture f;
    const auto created = f.call(
        R"({"id":"1","action":"create_product","data":{"sku":"AMMO-1",)"
        R"("name":"Practice ammunition","unitPrice":"0.25","quantity":0,)"
        R"("ammunition":{"manufacturer":"Example Arms","caliber":"9mm",)"
        R"("productType":"FMJ","packagingUnit":"case","unitsPerPackage":50,)"
        R"("supplierReference":"V-1","documentationReference":"DOC-1",)"
        R"("storageLocation":"Cabinet A","regulatoryClassification":"Class 1"}}})");
    REQUIRE(ok(created));
    const json::Value* product = created.find("data");
    REQUIRE(product);
    const json::Value* ammunition = product->find("ammunition");
    REQUIRE(ammunition);
    CHECK(ammunition->getString("caliber") == "9mm");
    CHECK(ammunition->getString("packagingUnit") == "case");
    CHECK(ammunition->find("unitsPerPackage")->number == 50);
    CHECK(ammunition->getString("documentationReference") == "DOC-1");

    const auto listed = f.call(
        R"({"id":"2","action":"get_products","data":{"includeInactive":true}})");
    REQUIRE(ok(listed));
    const json::Value* listedProduct =
        &listed.find("data")->find("products")->array.front();
    CHECK(listedProduct->find("ammunition")->getString("storageLocation") ==
          "Cabinet A");
}

TEST_CASE("create_product rejects malformed field types")
{
    Fixture f;

    auto bad = [&](const char* data)
    {
        auto r = f.call(std::string(R"({"id":"1","action":"create_product","data":)") +
                        data + "}");
        CHECK_FALSE(ok(r));
        CHECK(f.repo.createCalls == 0);
    };

    bad(R"({"sku":"A","name":"n"})");                                  // no price
    bad(R"({"sku":"A","name":"n","unitPrice":12.5})");                 // number price
    bad(R"({"sku":"A","name":"n","unitPrice":"1.234"})");              // 3 decimals
    bad(R"({"sku":"A","name":"n","unitPrice":"1e3"})");                // exponent
    bad(R"({"sku":"A","name":"n","unitPrice":"1","quantity":1.5})");   // fraction
    bad(R"({"sku":"A","name":"n","unitPrice":"1","quantity":"5"})");   // string int
    bad(R"({"sku":7,"name":"n","unitPrice":"1"})");                    // sku not text
    bad(R"({"sku":"A","name":"n","unitPrice":"1","reorderLevel":-1})");// negative
}

TEST_CASE("duplicate SKU is rejected")
{
    Fixture f;
    REQUIRE(ok(f.call(kCreate)));
    auto r = f.call(kCreate);
    CHECK_FALSE(ok(r));
    CHECK(r.getString("error") == "A product with this SKU already exists.");
}

TEST_CASE("update_product, get_product and deactivate_product")
{
    Fixture f;
    REQUIRE(ok(f.call(kCreate)));

    const std::string revision = editRevision(f.repo.products.at(1));
    auto upd = f.call(std::string(
                          R"({"id":"2","action":"update_product","data":{)"
                          R"("id":1,"sku":"CHR-001","name":"Better Chair",)"
                          R"("unitPrice":"2600.50","reorderLevel":3,)"
                          R"("revision":")") +
                      revision + "\"}}");
    REQUIRE(ok(upd));
    CHECK(upd.find("data")->getString("name") == "Better Chair");
    CHECK(upd.find("data")->getString("unitPrice") == "2600.50");
    CHECK(upd.find("data")->find("previousReorderLevel")->number == 2);

    auto get = f.call(R"({"id":"3","action":"get_product","data":{"id":1}})");
    REQUIRE(ok(get));
    CHECK(get.find("data")->getString("name") == "Better Chair");

    auto deact = f.call(R"({"id":"4","action":"deactivate_product","data":{"id":1}})");
    CHECK(ok(deact));

    auto list = f.call(R"({"id":"5","action":"get_products"})");
    CHECK(list.find("data")->find("products")->array.empty());

    auto all = f.call(
        R"({"id":"6","action":"get_products","data":{"includeInactive":true}})");
    CHECK(all.find("data")->find("products")->array.size() == 1);
    auto activate = f.call(
        R"({"id":"7","action":"activate_product","data":{"id":1}})");
    REQUIRE(ok(activate));
    auto activeList = f.call(R"({"id":"8","action":"get_products"})");
    CHECK(activeList.find("data")->find("products")->array.size() == 1);
}

TEST_CASE("update_product does not overwrite another user's edit")
{
    Fixture f;
    REQUIRE(ok(f.call(kCreate)));
    const auto loaded = f.call(R"({"id":"2","action":"get_product","data":{"id":1}})");
    const std::string revision = *loaded.find("data")->getString("revision");
    const auto save = [&](const char* name)
    {
        return f.call(std::string(
                          R"({"id":"3","action":"update_product","data":{)"
                          R"("id":1,"sku":"CHR-001","unitPrice":"2500.00",)"
                          R"("categoryId":1,"reorderLevel":2,"name":")") +
                      name + R"(","revision":")" + revision + "\"}}");
    };

    f.repo.products.at(1).quantity = 1;  // stock moves do not block an edit
    REQUIRE(ok(save("First editor")));

    const auto second = save("Second editor");
    CHECK_FALSE(ok(second));
    CHECK(second.getString("error") == kProductChanged);
    CHECK(f.repo.products.at(1).name == "First editor");
}

TEST_CASE("unknown product ids and missing ids are errors")
{
    Fixture f;
    CHECK_FALSE(ok(f.call(R"({"id":"1","action":"get_product","data":{"id":9}})")));
    CHECK_FALSE(ok(f.call(R"({"id":"1","action":"get_product","data":{}})")));
    CHECK_FALSE(ok(f.call(
        R"({"id":"1","action":"deactivate_product","data":{"id":9}})")));
}

TEST_CASE("get_categories lists categories")
{
    Fixture f;
    auto r = f.call(R"({"id":"1","action":"get_categories"})");
    REQUIRE(ok(r));
    CHECK(r.find("data")->find("categories")->array.size() == 2);
}

TEST_CASE("a failing service provider becomes an error response")
{
    MessageHandler handler;
    registerProductActions(handler, []() -> ProductService&
                           { throw std::runtime_error("Database is down."); });

    auto v = json::parse(handler.handle(R"({"id":"1","action":"get_products"})"));
    REQUIRE(v);
    CHECK_FALSE(v->find("ok")->boolean);
    CHECK(v->getString("error") == "Database is down.");
}

TEST_CASE("hostile text is carried as data, never interpreted")
{
    Fixture f;
    auto r = f.call(R"({"id":"1","action":"create_product","data":{)"
                    R"("sku":"A'; DROP TABLE products;--","name":"<script>x</script>",)"
                    R"("unitPrice":"1.00"}})");
    REQUIRE(ok(r));
    CHECK(r.find("data")->getString("name") == "<script>x</script>");
}
