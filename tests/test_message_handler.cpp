#include <doctest/doctest.h>

#include <stdexcept>

#include "desktop/Actions.h"
#include "desktop/MessageHandler.h"

namespace
{
    json::Value parseResponse(const std::string& text)
    {
        auto v = json::parse(text);
        REQUIRE_MESSAGE(v.has_value(), "response is not valid JSON: " << text);
        REQUIRE(v->isObject());
        return *v;
    }

    bool isOk(const json::Value& response)
    {
        const json::Value* ok = response.find("ok");
        return ok && ok->type == json::Value::Type::Bool && ok->boolean;
    }

    std::string errorOf(const json::Value& response)
    {
        return response.getString("error").value_or("");
    }

    MessageHandler makeHandler()
    {
        MessageHandler h;
        registerActions(h);
        return h;
    }
}

TEST_CASE("valid action returns a success response")
{
    auto h = makeHandler();
    auto r = parseResponse(h.handle(
        R"({"id":"1","action":"test_message","data":{"message":"hi"}})"));

    CHECK(isOk(r));
    CHECK(r.getString("id") == "1");
    const json::Value* data = r.find("data");
    REQUIRE(data);
    CHECK(data->getString("reply") == "Native host received: hi");
}

TEST_CASE("get_app_info returns name, version and status")
{
    auto h = makeHandler();
    auto r = parseResponse(h.handle(R"({"id":"7","action":"get_app_info"})"));

    CHECK(isOk(r));
    const json::Value* data = r.find("data");
    REQUIRE(data);
    CHECK(data->getString("name") == "Company Inventory System");
    CHECK(data->getString("version") == "0.1.0");
    CHECK(data->getString("status") == "development");
}

TEST_CASE("unknown action returns an error and echoes the id")
{
    auto h = makeHandler();
    auto r = parseResponse(h.handle(R"({"id":"9","action":"nope"})"));

    CHECK_FALSE(isOk(r));
    CHECK(r.getString("id") == "9");
    CHECK(errorOf(r).find("Unknown action") != std::string::npos);
}

TEST_CASE("missing action returns an error")
{
    auto h = makeHandler();
    auto r = parseResponse(h.handle(R"({"id":"2","data":{}})"));

    CHECK_FALSE(isOk(r));
    CHECK(r.getString("id") == "2");
}

TEST_CASE("non-string or empty action returns an error")
{
    auto h = makeHandler();
    CHECK_FALSE(isOk(parseResponse(h.handle(R"({"id":"1","action":5})"))));
    CHECK_FALSE(isOk(parseResponse(h.handle(R"({"id":"1","action":""})"))));
}

TEST_CASE("invalid JSON returns an error")
{
    auto h = makeHandler();
    CHECK_FALSE(isOk(parseResponse(h.handle("{not json"))));
    CHECK_FALSE(isOk(parseResponse(h.handle(""))));
    CHECK_FALSE(isOk(parseResponse(h.handle(R"({"id":"1"} trailing)"))));
}

TEST_CASE("non-object JSON returns an error")
{
    auto h = makeHandler();
    CHECK_FALSE(isOk(parseResponse(h.handle("[1,2,3]"))));
    CHECK_FALSE(isOk(parseResponse(h.handle("\"text\""))));
    CHECK_FALSE(isOk(parseResponse(h.handle("42"))));
}

TEST_CASE("missing required data returns an error")
{
    auto h = makeHandler();
    auto r = parseResponse(h.handle(
        R"({"id":"3","action":"test_message","data":{}})"));

    CHECK_FALSE(isOk(r));
    CHECK(errorOf(r) == "'message' is required.");

    // 'data' omitted entirely behaves like an empty object.
    CHECK_FALSE(isOk(parseResponse(h.handle(
        R"({"id":"3","action":"test_message"})"))));
}

TEST_CASE("data that is not an object returns an error")
{
    auto h = makeHandler();
    auto r = parseResponse(h.handle(
        R"({"id":"4","action":"test_message","data":"text"})"));

    CHECK_FALSE(isOk(r));
    CHECK(errorOf(r) == "'data' must be an object.");
}

TEST_CASE("oversized message returns an error")
{
    auto h = makeHandler();
    std::string big = R"({"id":"1","action":"test_message","data":{"message":")";
    big.append(1024 * 1024 + 1, 'x');
    big += "\"}}";

    auto r = parseResponse(h.handle(big));
    CHECK_FALSE(isOk(r));
    CHECK(errorOf(r) == "Message too large.");
}

TEST_CASE("exceptions thrown by actions become error responses")
{
    MessageHandler h;
    h.registerAction("boom", [](const json::Value&) -> std::string
                     { throw std::runtime_error("kaboom"); });
    h.registerAction("weird", [](const json::Value&) -> std::string
                     { throw 42; });

    CHECK(errorOf(parseResponse(h.handle(R"({"id":"1","action":"boom"})"))) ==
          "kaboom");
    CHECK(errorOf(parseResponse(h.handle(R"({"id":"1","action":"weird"})"))) ==
          "Unexpected error.");
}

TEST_CASE("ids are echoed so concurrent requests can be matched")
{
    auto h = makeHandler();
    for (const char* id : {"1", "2", "3"})
    {
        std::string req = std::string(R"({"id":")") + id +
                          R"(","action":"get_app_info"})";
        CHECK(parseResponse(h.handle(req)).getString("id") == id);
    }
}

TEST_CASE("aliases dispatch, authorize and audit under the canonical name")
{
    MessageHandler handler;
    std::string authorized, audited;
    handler.setAuthorizationHandler(
        [&authorized](const std::string& action, const json::Value&)
        { authorized = action; });
    handler.setAuditHandler(
        [&audited](const std::string& action, const json::Value&,
                   const std::string&, std::optional<int>)
        { audited = action; });
    handler.registerAction("get_users",
                           [](const json::Value&) { return R"({"ok":1})"; });
    handler.registerAlias("users.list", "get_users");

    CHECK(isOk(parseResponse(
        handler.handle(R"({"id":"1","action":"users.list"})"))));
    CHECK(authorized == "get_users");
    CHECK(audited == "get_users");
}

TEST_CASE("invalid alias registrations are rejected")
{
    MessageHandler handler;
    handler.registerAction("a", [](const json::Value&) { return "1"; });
    CHECK_THROWS_AS(handler.registerAlias("x.y", "missing"),
                    std::logic_error);
    CHECK_THROWS_AS(handler.registerAlias("a", "a"), std::logic_error);
    CHECK_THROWS_AS(handler.registerAlias("bad name", "a"),
                    std::logic_error);
    handler.registerAlias("x.y", "a");
    CHECK_THROWS_AS(handler.registerAlias("x.y", "a"), std::logic_error);
}

TEST_CASE("every namespaced alias maps to a registered action")
{
    MessageHandler handler;
    for (const char* name :
         {"get_users", "create_user", "update_user", "deactivate_user",
          "activate_user", "get_role_permissions", "set_role_permissions",
          "list_assignments", "create_assignment", "complete_assignment",
          "review_stock_count",
          "search_staff_records", "get_staff_record", "get_report"})
        handler.registerAction(name,
                               [](const json::Value&) { return "{}"; });
    CHECK_NOTHROW(registerActionAliases(handler));
}

TEST_CASE("action names with unexpected characters are rejected")
{
    auto h = makeHandler();
    for (const char* name : {"../etc", "a b", "a;b", "x\\y", "a-b"})
    {
        const std::string request = std::string(R"({"id":"1","action":")") +
                                    (std::string(name) == "x\\y" ? "x\\\\y"
                                                                  : name) +
                                    R"("})";
        const auto r = parseResponse(h.handle(request));
        CHECK_FALSE(isOk(r));
        CHECK(errorOf(r) == "Invalid 'action'.");
    }
    const std::string longName(101, 'a');
    CHECK(errorOf(parseResponse(h.handle(
              R"({"id":"1","action":")" + longName + R"("})"))) ==
          "Invalid 'action'.");
}

TEST_CASE("audit callback receives the resolved actor only after success")
{
    MessageHandler handler;
    int audited = 0;
    handler.setAuditActorResolver(
        [](const json::Value& data) -> std::optional<int>
        {
            const auto token = data.getString("sessionToken");
            return token && *token == "opaque-session"
                       ? std::optional<int>(17)
                       : std::nullopt;
        });
    handler.setAuditHandler(
        [&audited](const std::string& action, const json::Value&,
                   const std::string& result, std::optional<int> actor)
        {
            CHECK(action == "change");
            CHECK(result == R"({"id":4})");
            CHECK(actor == 17);
            ++audited;
        });
    handler.registerAction("change",
                          [](const json::Value&) { return R"({"id":4})"; });
    handler.registerAction("fail",
                          [](const json::Value&) -> std::string
                          { throw std::runtime_error("failed"); });

    CHECK(isOk(parseResponse(handler.handle(
        R"({"id":"1","action":"change","data":{"sessionToken":"opaque-session"}})"))));
    CHECK(audited == 1);
    CHECK_FALSE(isOk(parseResponse(handler.handle(
        R"({"id":"2","action":"fail"})"))));
    CHECK(audited == 1);
}

TEST_CASE("post-action callback runs only after a successful action")
{
    MessageHandler handler;
    int completed = 0;
    handler.setPostActionHandler(
        [&completed](const std::string& action, const json::Value&,
                     const std::string& result, std::optional<int> actor)
        {
            CHECK(action == "change");
            CHECK(result == R"({"id":4})");
            CHECK(actor == 17);
            ++completed;
        });
    handler.setAuditActorResolver(
        [](const json::Value&) { return std::optional<int>(17); });
    handler.registerAction("change",
                           [](const json::Value&) { return R"({"id":4})"; });
    handler.registerAction("fail",
                           [](const json::Value&) -> std::string
                           { throw std::runtime_error("failed"); });

    CHECK(isOk(parseResponse(handler.handle(
        R"({"id":"1","action":"change"})"))));
    CHECK(completed == 1);
    CHECK_FALSE(isOk(parseResponse(handler.handle(
        R"({"id":"2","action":"fail"})"))));
    CHECK(completed == 1);
}

TEST_CASE("post-action failure reports that the original action completed")
{
    MessageHandler handler;
    handler.setPostActionHandler(
        [](const std::string&, const json::Value&, const std::string&,
           std::optional<int>)
        { throw std::runtime_error("notification storage failed"); });
    handler.registerAction("change",
                           [](const json::Value&) { return R"({"id":4})"; });

    const auto response = parseResponse(
        handler.handle(R"({"id":"1","action":"change"})"));
    CHECK_FALSE(isOk(response));
    CHECK(response.find("actionCompleted")->boolean);
    CHECK(errorOf(response).find("notification storage failed") !=
          std::string::npos);
}

TEST_CASE("failed password changes are audited with a fixed failure marker")
{
    MessageHandler handler;
    std::string auditedAction;
    std::string auditedResult;
    std::optional<int> auditedActor;
    handler.setAuditActorResolver(
        [](const json::Value&) { return std::optional<int>(17); });
    handler.setAuditHandler(
        [&](const std::string& action, const json::Value&,
            const std::string& result, std::optional<int> actor)
        {
            auditedAction = action;
            auditedResult = result;
            auditedActor = actor;
        });
    handler.registerAction(
        "change_my_password",
        [](const json::Value&) -> std::string
        { throw std::runtime_error("Current password is incorrect."); });

    const auto response = parseResponse(handler.handle(
        R"({"id":"1","action":"change_my_password","data":{"currentPassword":"never-audit-this","newPassword":"also-secret"}})"));

    CHECK_FALSE(isOk(response));
    CHECK(auditedAction == "change_my_password");
    CHECK(auditedResult == R"({"actionFailed":true})");
    CHECK(auditedResult.find("never-audit-this") == std::string::npos);
    CHECK(auditedActor == 17);
}

TEST_CASE("audit persistence failures distinguish completed actions")
{
    MessageHandler handler;
    int postActionCalls = 0;
    handler.setAuditHandler(
        [](const std::string&, const json::Value&, const std::string&,
           std::optional<int>)
        { throw std::runtime_error("database unavailable"); });
    handler.setPostActionHandler(
        [&postActionCalls](const std::string&, const json::Value&,
                           const std::string&, std::optional<int>)
        { ++postActionCalls; });
    handler.registerAction("change",
                           [](const json::Value&) { return R"({"id":8})"; });

    const auto response = parseResponse(
        handler.handle(R"({"id":"3","action":"change"})"));
    CHECK_FALSE(isOk(response));
    const json::Value* completed = response.find("actionCompleted");
    REQUIRE(completed);
    CHECK(completed->type == json::Value::Type::Bool);
    CHECK(completed->boolean);
    CHECK(errorOf(response) ==
          "Action completed, but audit logging failed: database unavailable");
    CHECK(postActionCalls == 1);
}
