#include <doctest/doctest.h>

#include "FakeAuthRepository.h"
#include "desktop/AuthenticationActions.h"

TEST_CASE("authentication actions expose session profile without credentials")
{
    FakeAuthRepository repository;
    UserCredential credential;
    credential.user.id = 2;
    credential.user.username = "operator";
    credential.user.fullName = "Store Operator";
    credential.user.role = "operator";
    credential.user.permissions = {"dashboard.view"};
    credential.passwordHash = "fake-hash:correct horse battery staple";
    repository.users.emplace("operator", credential);

    FakePasswordHasher hasher;
    AuthenticationService service(repository, hasher);
    MessageHandler handler;
    registerAuthenticationActions(
        handler, [&]() -> AuthenticationService& { return service; });

    const auto parsed = json::parse(handler.handle(
        R"({"id":"1","action":"login","data":{"username":"operator","password":"correct horse battery staple"}})"));
    REQUIRE(parsed);
    REQUIRE(parsed->find("ok")->boolean);
    const json::Value* data = parsed->find("data");
    REQUIRE(data);
    CHECK(data->getString("sessionToken") == "session-1");
    const json::Value* user = data->find("user");
    REQUIRE(user);
    CHECK(user->getString("fullName") == "Store Operator");
    const json::Value* permissions = user->find("permissions");
    REQUIRE(permissions);
    CHECK(permissions->type == json::Value::Type::Array);
    CHECK_FALSE(user->find("passwordHash"));

    const auto current = json::parse(handler.handle(
        R"({"id":"2","action":"get_current_session","data":{"sessionToken":"session-1"}})"));
    REQUIRE(current);
    REQUIRE(current->find("ok")->boolean);
    CHECK(current->find("data")->find("user")->getString("role") ==
          "operator");
}

TEST_CASE("message authorization denies protected actions without a session")
{
    MessageHandler handler;
    handler.registerAction("protected", [](const json::Value&)
                           { return "{}"; });
    handler.setAuthorizationHandler(
        [](const std::string&, const json::Value& data)
        {
            const json::Value* token = data.find("sessionToken");
            if (!token || token->string != "valid")
                throw std::runtime_error("Authentication required.");
        });

    auto response = json::parse(
        handler.handle(R"({"id":"1","action":"protected"})"));
    REQUIRE(response);
    CHECK_FALSE(response->find("ok")->boolean);
    CHECK(response->getString("error") == "Authentication required.");
}
