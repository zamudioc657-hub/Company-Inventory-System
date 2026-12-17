#include <doctest/doctest.h>

#include <stdexcept>

#include "FakeAuthRepository.h"
#include "FakeProductRepository.h"
#include "FakePurchaseOrderRepository.h"
#include "application/ServiceErrors.h"
#include "application/PurchaseOrderService.h"
#include "desktop/PurchaseOrderActions.h"

TEST_CASE("purchase order service validates lines and records pending requests")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    PurchaseOrderItem line;
    line.productId = 12;
    line.requestedQuantity = 8;

    const PurchaseOrder order =
        service.createOrder(4, 3, {line}, "  Urgent restock  ");
    CHECK(order.id == 1);
    CHECK(order.status == PurchaseOrderStatus::Pending);
    CHECK(order.supplierId == 4);
    CHECK(order.createdBy == 3);
    CHECK(order.notes == "Urgent restock");
    REQUIRE(order.items.size() == 1);
    CHECK(order.items.front().requestedQuantity == 8);
    REQUIRE(order.history.size() == 1);
    CHECK(order.history.front().status == PurchaseOrderStatus::Pending);
}

TEST_CASE("purchase order service rejects invalid and duplicate request lines")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    PurchaseOrderItem line;
    line.productId = 12;
    line.requestedQuantity = 0;
    CHECK_THROWS_AS(service.createOrder(4, 3, {line}, ""), ValidationError);
    line.requestedQuantity = 1;
    CHECK_THROWS_AS(
        service.createOrder(4, 3, {line, line}, ""), ValidationError);
    CHECK_THROWS_AS(service.createOrder(4, 3, {}, ""), ValidationError);
    CHECK(repository.orders.empty());
}

TEST_CASE("purchase order service applies the request lifecycle")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    PurchaseOrderItem line;
    line.productId = 12;
    line.requestedQuantity = 4;
    const PurchaseOrder created = service.createOrder(4, 3, {line}, "");

    CHECK(service.approveOrder(created.id, 7).status ==
          PurchaseOrderStatus::Approved);
    const PurchaseOrder received = service.receiveOrder(created.id, 7);
    CHECK(received.status == PurchaseOrderStatus::Received);
    CHECK(received.history.size() == 3);
    CHECK_THROWS(service.cancelOrder(created.id, 7, "too late"));

    const PurchaseOrder next = service.createOrder(4, 3, {line}, "");
    CHECK(service.cancelOrder(next.id, 7, "not needed").status ==
          PurchaseOrderStatus::Cancelled);
}

TEST_CASE("purchase order receiving validates optional batch details")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    PurchaseOrderItem line;
    line.productId = 12;
    line.requestedQuantity = 4;
    const PurchaseOrder order = service.createOrder(4, 3, {line}, "");
    service.approveOrder(order.id, 7);

    StockBatchDetails batch;
    batch.batchNumber = "LOT-1";
    batch.manufacturingDate = "2026-04-01";
    batch.expirationDate = "2026-03-31";
    CHECK_THROWS_WITH_AS(
        service.receiveOrder(order.id, 7, {{12, batch}}),
        "Manufacturing date cannot be after the expiration date.",
        ValidationError);
    CHECK(repository.orders.at(order.id).status ==
          PurchaseOrderStatus::Approved);

    batch.expirationDate = "2027-03-31";
    CHECK(service.receiveOrder(order.id, 7, {{12, batch}}).status ==
          PurchaseOrderStatus::Received);
}

TEST_CASE("purchase order service validates ids and note length")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    PurchaseOrderItem line;
    line.productId = 12;
    line.requestedQuantity = 1;
    CHECK_THROWS_AS(service.createOrder(0, 3, {line}, ""), ValidationError);
    CHECK_THROWS_AS(service.createOrder(4, 0, {line}, ""), ValidationError);
    CHECK_THROWS_AS(
        service.createOrder(4, 3, {line}, std::string(501, 'x')),
        ValidationError);
    CHECK_THROWS_AS(service.getOrder(0), ValidationError);
    CHECK_THROWS_WITH_AS(service.getOrder(100),
                         "Purchase order not found.", NotFoundError);
}

TEST_CASE("purchase order actions require the procurement permission")
{
    FakeAuthRepository repository;
    UserCredential credential;
    credential.user.id = 5;
    credential.user.username = "admin";
    credential.user.fullName = "Admin";
    credential.user.role = "admin";
    credential.user.permissions = {"purchases.manage"};
    credential.passwordHash =
        "fake-hash:correct horse battery staple";
    repository.users.emplace(credential.user.username, credential);
    FakePasswordHasher hasher;
    AuthenticationService authentication(repository, hasher);
    const LoginResult login =
        authentication.login("admin", "correct horse battery staple");
    for (const char* action : {
             "list_purchase_orders", "get_purchase_order",
             "create_purchase_order", "approve_purchase_order",
             "receive_purchase_order", "cancel_purchase_order"})
        CHECK_NOTHROW(authentication.authorize(login.sessionToken, action));

    repository.users.at("admin").user.permissions.clear();
    CHECK_THROWS_WITH_AS(
        authentication.authorize(login.sessionToken, "create_purchase_order"),
        "You are not authorized to perform this action.", ValidationError);
}

TEST_CASE("purchase order actions create using authenticated user and list orders")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    MessageHandler handler;
    User admin;
    admin.id = 7;
    admin.fullName = "Admin";
    registerPurchaseOrderActions(
        handler,
        [&]() -> PurchaseOrderService& { return service; },
        [&](const std::string& token)
        {
            if (token != "session")
                throw std::runtime_error("Authentication required.");
            return admin;
        });

    const auto created = json::parse(handler.handle(
        R"({"id":"1","action":"create_purchase_order","data":{"sessionToken":"session","supplierId":4,"items":[{"productId":12,"requestedQuantity":5}]}})"));
    REQUIRE(created);
    REQUIRE(created->find("ok")->boolean);
    CHECK(created->find("data")->find("createdBy")->number == 7);
    CHECK(created->find("data")->find("status")->string == "pending");

    const auto listed = json::parse(handler.handle(
        R"({"id":"2","action":"list_purchase_orders","data":{"sessionToken":"session"}})"));
    REQUIRE(listed);
    REQUIRE(listed->find("ok")->boolean);
    CHECK(listed->find("data")->find("purchaseOrders")->array.size() == 1);
}

TEST_CASE("purchase order actions reject malformed items and missing sessions")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    MessageHandler handler;
    User admin;
    admin.id = 7;
    registerPurchaseOrderActions(
        handler,
        [&]() -> PurchaseOrderService& { return service; },
        [&](const std::string& token)
        {
            if (token != "session")
                throw std::runtime_error("Authentication required.");
            return admin;
        });

    const auto malformed = json::parse(handler.handle(
        R"({"id":"1","action":"create_purchase_order","data":{"sessionToken":"session","supplierId":4,"items":[{"productId":12,"requestedQuantity":1.5}]}})"));
    REQUIRE(malformed);
    CHECK_FALSE(malformed->find("ok")->boolean);

    const auto unauthenticated = json::parse(handler.handle(
        R"({"id":"2","action":"create_purchase_order","data":{"supplierId":4,"items":[{"productId":12,"requestedQuantity":1}]}})"));
    REQUIRE(unauthenticated);
    CHECK_FALSE(unauthenticated->find("ok")->boolean);
    CHECK(repository.orders.empty());
}

TEST_CASE("purchase order receive action validates supplied batch data")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    MessageHandler handler;
    User admin;
    admin.id = 7;
    registerPurchaseOrderActions(
        handler,
        [&]() -> PurchaseOrderService& { return service; },
        [&](const std::string&) { return admin; });

    const auto created = json::parse(handler.handle(
        R"({"id":"1","action":"create_purchase_order","data":{"sessionToken":"session","supplierId":4,"items":[{"productId":12,"requestedQuantity":5}]}})"));
    REQUIRE(created);
    REQUIRE(created->find("ok")->boolean);
    const auto approved = json::parse(handler.handle(
        R"({"id":"2","action":"approve_purchase_order","data":{"sessionToken":"session","id":1}})"));
    REQUIRE(approved);
    REQUIRE(approved->find("ok")->boolean);

    const auto invalidBatch = json::parse(handler.handle(
        R"({"id":"3","action":"receive_purchase_order","data":{"sessionToken":"session","id":1,"batches":[{"productId":12,"batchNumber":"LOT-1","expirationDate":"2025-02-30"}]}})"));
    REQUIRE(invalidBatch);
    CHECK_FALSE(invalidBatch->find("ok")->boolean);
    CHECK(repository.orders.at(1).status == PurchaseOrderStatus::Approved);

    const auto received = json::parse(handler.handle(
        R"({"id":"4","action":"receive_purchase_order","data":{"sessionToken":"session","id":1,"batches":[{"productId":12,"batchNumber":"LOT-1","manufacturingDate":"2026-01-01","expirationDate":"2027-01-01","supplierReference":"INV-1"}]}})"));
    REQUIRE(received);
    CHECK(received->find("ok")->boolean);
    CHECK(repository.orders.at(1).status == PurchaseOrderStatus::Received);
}

TEST_CASE("ammunition purchase orders convert packages and require lot numbers")
{
    FakePurchaseOrderRepository repository;
    PurchaseOrderService service(repository);
    FakeProductRepository productRepository;
    Product ammunition;
    ammunition.id = 12;
    ammunition.sku = "AMMO-12";
    ammunition.name = "Practice round";
    ammunition.ammunition = AmmunitionDetails{
        "Example Arms", "9mm", "FMJ", "case", 50};
    productRepository.products.emplace(ammunition.id, ammunition);
    ProductService productService(productRepository);
    MessageHandler handler;
    User admin;
    admin.id = 7;
    registerPurchaseOrderActions(
        handler,
        [&]() -> PurchaseOrderService& { return service; },
        [&](const std::string&) { return admin; },
        [&]() -> ProductService& { return productService; });

    const auto created = json::parse(handler.handle(
        R"({"id":"1","action":"create_purchase_order","data":{"sessionToken":"session","supplierId":4,"items":[{"productId":12,"requestedQuantity":2,"quantityUnit":"packages"}]}})"));
    REQUIRE(created);
    REQUIRE(created->find("ok")->boolean);
    CHECK(created->find("data")->find("items")->array.front()
              .find("requestedQuantity")->number == 100);

    const auto approved = json::parse(handler.handle(
        R"({"id":"2","action":"approve_purchase_order","data":{"sessionToken":"session","id":1}})"));
    REQUIRE(approved);
    REQUIRE(approved->find("ok")->boolean);

    const auto missingLot = json::parse(handler.handle(
        R"({"id":"3","action":"receive_purchase_order","data":{"sessionToken":"session","id":1}})"));
    REQUIRE(missingLot);
    CHECK_FALSE(missingLot->find("ok")->boolean);

    const auto received = json::parse(handler.handle(
        R"({"id":"4","action":"receive_purchase_order","data":{"sessionToken":"session","id":1,"batches":[{"productId":12,"batchNumber":"LOT-1"}]}})"));
    REQUIRE(received);
    CHECK(received->find("ok")->boolean);
}
