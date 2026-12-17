#include <doctest/doctest.h>

#include "FakeAssignmentRepository.h"
#include "FakeAuthRepository.h"
#include "application/ServiceErrors.h"
#include "desktop/AssignmentActions.h"

namespace
{
    const std::vector<std::string> kStaffPermissions = {
        "staff.dashboard.view", "staff.assignments.view",
        "staff.assignments.complete", "staff.records.search",
        "staff.reports.view"};

    User staffUser(int id, std::vector<std::string> permissions = kStaffPermissions)
    {
        User user;
        user.id = id;
        user.username = "staff" + std::to_string(id);
        user.role = "staff";
        user.permissions = std::move(permissions);
        return user;
    }

    User adminUser()
    {
        User user;
        user.id = 1;
        user.username = "admin";
        user.role = "admin";
        user.permissions = {"assignments.manage"};
        return user;
    }

    struct Fixture
    {
        FakeAssignmentRepository repository;
        AssignmentService service{repository};

        Fixture()
        {
            repository.products[10] = {"ITEM-001", "Widget", 100, true};
            repository.products[11] = {"ITEM-002", "Gadget", 5, true};
            repository.add(1, 10, 2);                          // staff 2
            repository.add(2, 11, 3);                          // staff 3
            repository.add(3, 10, 2, assignment::kReview);     // staff 2
        }
    };

    // Full action stack with real session handling.
    struct ActionFixture
    {
        FakeAssignmentRepository repository;
        AssignmentService service{repository};
        FakeAuthRepository authRepository;
        FakePasswordHasher hasher;
        AuthenticationService authentication{authRepository, hasher};
        MessageHandler handler;
        std::string token;
        std::string adminToken;

        ActionFixture()
        {
            repository.products[10] = {"ITEM-001", "Widget", 100, true};
            repository.products[11] = {"ITEM-002", "Gadget", 5, true};
            repository.add(1, 10, 2);
            repository.add(2, 11, 3);

            UserCredential credential;
            credential.user = staffUser(2);
            credential.passwordHash = "fake-hash:correct horse battery staple";
            authRepository.users.emplace("staff2", credential);
            token = authentication.login(
                "staff2", "correct horse battery staple").sessionToken;
            UserCredential adminCredential;
            adminCredential.user = adminUser();
            adminCredential.passwordHash =
                "fake-hash:correct horse battery staple";
            authRepository.users.emplace("admin", adminCredential);
            adminToken = authentication.login(
                "admin", "correct horse battery staple").sessionToken;

            registerAssignmentActions(
                handler,
                [this]() -> AssignmentService& { return service; },
                [this]() -> AuthenticationService& { return authentication; });
        }

        json::Value call(const std::string& action, const std::string& data)
        {
            const auto response = json::parse(handler.handle(
                "{\"id\":\"1\",\"action\":\"" + action +
                "\",\"data\":{\"sessionToken\":" + json::quote(token) +
                (data.empty() ? "" : "," + data) + "}}"));
            REQUIRE(response);
            return *response;
        }
    };

    bool ok(const json::Value& response)
    {
        const json::Value* value = response.find("ok");
        return value && value->boolean;
    }
}

TEST_CASE("staff only list their own assignments")
{
    Fixture f;
    const auto mine = f.service.listMine(staffUser(2), {});
    REQUIRE(mine.size() == 2);
    for (const Assignment& a : mine)
        CHECK(a.assignedTo == 2);
    CHECK(f.repository.lastUserIdSeen == 2);
}

TEST_CASE("a staff member cannot read, start or complete another user's assignment")
{
    Fixture f;
    // Assignment 2 belongs to user 3; user 2 guesses its id.
    CHECK_THROWS_AS(f.service.getMine(staffUser(2), 2), NotFoundError);
    CHECK_THROWS(f.service.start(staffUser(2), 2));
    CHECK_THROWS(f.service.complete(staffUser(2), 2, 5, ""));
    CHECK(f.repository.find(2)->status == assignment::kPending);
    CHECK(f.repository.products.at(11).quantity == 5);
    CHECK(f.repository.adjustments == 0);
}

TEST_CASE("staff without the permission are refused")
{
    Fixture f;
    const User nothing = staffUser(2, {});
    CHECK_THROWS_AS(f.service.listMine(nothing, {}), ValidationError);
    CHECK_THROWS_AS(f.service.complete(nothing, 1, 95, ""), ValidationError);
    CHECK_THROWS_AS(f.service.report(nothing, StaffReportType::Inventory, {}, 1, 10),
                    ValidationError);
    CHECK_THROWS_AS(f.service.create(staffUser(2), NewAssignment{10, 2, 0}),
                    ValidationError);
    CHECK_THROWS_AS(f.service.listAll(staffUser(2), {}), ValidationError);
}

TEST_CASE("completing a stock count adjusts stock through the backend")
{
    Fixture f;
    const CompletionResult result =
        f.service.complete(staffUser(2), 1, 95, "  counted twice ");
    CHECK(result.adjusted);
    CHECK(result.previousQuantity == 100);
    CHECK(result.newQuantity == 95);
    CHECK(result.assignment.status == assignment::kCompleted);
    CHECK(result.assignment.variance == -5);
    CHECK(f.repository.products.at(10).quantity == 95);
    CHECK(f.repository.find(1)->completionNotes == "counted twice");

    // A completed assignment cannot be completed again.
    CHECK_THROWS_AS(f.service.complete(staffUser(2), 1, 90, ""),
                    ValidationError);
    CHECK(f.repository.products.at(10).quantity == 95);
}

TEST_CASE("a matching count closes the task without an adjustment")
{
    Fixture f;
    const CompletionResult result = f.service.complete(staffUser(2), 1, 100, "");
    CHECK_FALSE(result.adjusted);
    CHECK(f.repository.adjustments == 0);
    CHECK(f.repository.find(1)->status == assignment::kCompleted);
}

TEST_CASE("variances over ten percent wait for admin approval")
{
    Fixture f;
    const CompletionResult result =
        f.service.complete(staffUser(2), 1, 111, "count checked");
    CHECK_FALSE(result.adjusted);
    CHECK(result.assignment.variance == 11);
    CHECK(result.assignment.approvalStatus == assignment::kApprovalPending);
    CHECK(f.repository.products.at(10).quantity == 100);
    CHECK(f.repository.adjustments == 0);

    const Assignment approved =
        f.service.reviewCount(adminUser(), 1, true, "verified");
    CHECK(approved.approvalStatus == assignment::kApprovalApproved);
    CHECK(approved.approvedBy == 1);
    CHECK(approved.approvalNotes == "verified");
    CHECK(approved.movementReference == approved.countReference);
    CHECK(f.repository.products.at(10).quantity == 111);
    CHECK(f.repository.adjustments == 1);
}

TEST_CASE("a ten percent variance is adjusted without approval")
{
    Fixture f;
    const CompletionResult result =
        f.service.complete(staffUser(2), 1, 110, "");
    CHECK(result.adjusted);
    CHECK(result.assignment.variance == 10);
    CHECK(result.assignment.approvalStatus ==
          assignment::kApprovalNotRequired);
    CHECK(f.repository.products.at(10).quantity == 110);
}

TEST_CASE("a nonzero count against zero expected stock needs approval")
{
    Fixture f;
    f.repository.products[12] = {"ITEM-003", "Empty Widget", 0, true};
    f.repository.add(4, 12, 2);
    const CompletionResult result =
        f.service.complete(staffUser(2), 4, 1, "");
    CHECK_FALSE(result.adjusted);
    CHECK(result.assignment.variance == 1);
    CHECK(result.assignment.approvalStatus == assignment::kApprovalPending);
    CHECK(f.repository.products.at(12).quantity == 0);
}

TEST_CASE("an admin can reject a significant count without changing stock")
{
    Fixture f;
    f.service.complete(staffUser(2), 1, 120, "");
    const Assignment rejected =
        f.service.reviewCount(adminUser(), 1, false, "recount required");
    CHECK(rejected.approvalStatus == assignment::kApprovalRejected);
    CHECK(rejected.approvalNotes == "recount required");
    CHECK(f.repository.products.at(10).quantity == 100);
    CHECK(f.repository.adjustments == 0);
    CHECK_THROWS(f.service.reviewCount(adminUser(), 1, true, ""));
    CHECK_THROWS_AS(f.service.reviewCount(staffUser(2), 1, true, ""),
                    ValidationError);
}

TEST_CASE("completion input is validated")
{
    Fixture f;
    CHECK_THROWS_AS(f.service.complete(staffUser(2), 1, std::nullopt, ""),
                    ValidationError);               // count needs a quantity
    CHECK_THROWS_AS(f.service.complete(staffUser(2), 1, -1, ""),
                    ValidationError);
    CHECK_THROWS_AS(f.service.complete(staffUser(2), 1, 5, std::string(401, 'x')),
                    ValidationError);
    CHECK_THROWS_AS(f.service.complete(staffUser(2), 3, 5, ""),
                    ValidationError);               // review takes no quantity
    CHECK_NOTHROW(f.service.complete(staffUser(2), 3, std::nullopt, "reviewed"));
    CHECK(f.repository.adjustments == 0);
}

TEST_CASE("record search and detail only expose assigned products")
{
    Fixture f;
    const auto found = f.service.searchRecords(staffUser(2), {});
    REQUIRE(found.size() == 1);
    CHECK(found.front().productId == 10);

    CHECK_NOTHROW(f.service.getRecord(staffUser(2), 10));
    // Product 11 exists but is only assigned to someone else.
    CHECK_THROWS_AS(f.service.getRecord(staffUser(2), 11), NotFoundError);
    CHECK_THROWS_AS(f.service.getRecord(staffUser(2), 999), NotFoundError);

    StaffRecordFilter badDate;
    badDate.dateFrom = "2026-13-40";
    CHECK_THROWS_AS(f.service.searchRecords(staffUser(2), badDate),
                    ValidationError);
}

TEST_CASE("staff reports are scoped to the user and only keep the date range")
{
    Fixture f;
    ReportFilter filter;
    filter.dateFrom = "2026-01-01";
    filter.productId = 11;
    filter.userId = 3;
    f.service.report(staffUser(2), StaffReportType::Transactions, filter, 1, 20);
    CHECK(f.repository.lastUserIdSeen == 2);
    CHECK(f.repository.lastReportFilter.dateFrom == "2026-01-01");
    CHECK(f.repository.lastReportFilter.productId == 0);
    CHECK(f.repository.lastReportFilter.userId == 0);
}

TEST_CASE("administrators create assignments as themselves")
{
    Fixture f;
    NewAssignment request;
    request.productId = 10;
    request.assignedTo = 2;
    request.assignedBy = 999;  // ignored: the actor is the assigner
    const Assignment created = f.service.create(adminUser(), request);
    CHECK(created.assignedBy == 1);

    request.type = "SHIPPING";
    CHECK_THROWS_AS(f.service.create(adminUser(), request), ValidationError);
    request.type = assignment::kStockCount;
    request.dueDate = "tomorrow";
    CHECK_THROWS_AS(f.service.create(adminUser(), request), ValidationError);
}

TEST_CASE("actions use the session user and ignore a forged user id")
{
    ActionFixture f;
    const auto list = f.call("list_my_assignments", "\"assignedTo\":3,\"userId\":3");
    REQUIRE(ok(list));
    const auto& items = list.find("data")->find("assignments")->array;
    REQUIRE(items.size() == 1);
    CHECK(items.front().find("id")->number == 1);
    CHECK(f.repository.lastUserIdSeen == 2);

    CHECK_FALSE(ok(f.call("get_my_assignment", "\"id\":2")));
    CHECK_FALSE(ok(f.call("complete_assignment", "\"id\":2,\"actualQuantity\":1")));
    CHECK(f.repository.products.at(11).quantity == 5);
}

TEST_CASE("complete_assignment returns the adjustment outcome")
{
    ActionFixture f;
    const auto done = f.call(
        "complete_assignment",
        "\"id\":1,\"actualQuantity\":95,\"systemQuantity\":100,\"notes\":\"ok\"");
    REQUIRE(ok(done));
    const json::Value* data = done.find("data");
    CHECK(data->find("id")->number == 1);
    CHECK(data->find("adjusted")->boolean);
    CHECK(data->find("previousQuantity")->number == 100);
    CHECK(data->find("newQuantity")->number == 95);

    CHECK_FALSE(ok(f.call("complete_assignment", "\"id\":1.5,\"actualQuantity\":1")));
    CHECK_FALSE(ok(f.call("complete_assignment", "\"id\":1,\"actualQuantity\":\"95\"")));
}

TEST_CASE("a count is refused when stock changed after the task was opened")
{
    ActionFixture f;
    CHECK_FALSE(ok(f.call("complete_assignment",
                          "\"id\":1,\"actualQuantity\":95")));
    f.repository.products.at(10).quantity = 90;  // another employee's issue
    CHECK_FALSE(ok(f.call(
        "complete_assignment",
        "\"id\":1,\"actualQuantity\":95,\"systemQuantity\":100")));
    CHECK(f.repository.products.at(10).quantity == 90);
    CHECK(ok(f.call("complete_assignment",
                    "\"id\":1,\"actualQuantity\":88,\"systemQuantity\":90")));
}

TEST_CASE("significant count completion is held until an admin reviews it")
{
    ActionFixture f;
    const auto done = f.call(
        "complete_assignment",
        "\"id\":1,\"actualQuantity\":115,\"systemQuantity\":100");
    REQUIRE(ok(done));
    const json::Value* assignment = done.find("data")->find("assignment");
    REQUIRE(assignment);
    CHECK(assignment->find("countReference")->string == "SC-1");
    CHECK(assignment->find("approvalStatus")->string == "PENDING");
    CHECK(f.repository.products.at(10).quantity == 100);

    f.token = f.adminToken;
    const auto approved = f.call(
        "review_stock_count",
        "\"id\":1,\"decision\":\"APPROVE\",\"notes\":\"confirmed\"");
    REQUIRE(ok(approved));
    const json::Value* reviewed = approved.find("data");
    CHECK(reviewed->find("approvalStatus")->string == "APPROVED");
    CHECK(reviewed->find("movementReference")->string == "SC-1");
    CHECK(f.repository.products.at(10).quantity == 115);

    CHECK_FALSE(ok(f.call("review_stock_count",
                          "\"id\":1,\"decision\":\"REJECT\"")));
}

TEST_CASE("staff actions require a session and the right permissions")
{
    ActionFixture f;
    f.token = "not-a-session";
    CHECK_FALSE(ok(f.call("get_staff_dashboard", "")));

    // Administrator-only actions are denied by the permission map.
    AuthenticationService& auth = f.authentication;
    f.token = auth.login("staff2", "correct horse battery staple").sessionToken;
    CHECK_THROWS_AS(auth.authorize(f.token, "create_assignment"),
                    ValidationError);
    CHECK_THROWS_AS(auth.authorize(f.token, "list_assignments"),
                    ValidationError);
    CHECK_THROWS_AS(auth.authorize(f.token, "review_stock_count"),
                    ValidationError);
    CHECK_THROWS_AS(auth.authorize(f.token, "record_stock_movement"),
                    ValidationError);
    CHECK_THROWS_AS(auth.authorize(f.token, "get_products"), ValidationError);
    CHECK_NOTHROW(auth.authorize(f.token, "complete_assignment"));
    CHECK_NOTHROW(auth.authorize(f.token, "get_staff_report"));
}
