#include "desktop/AuthenticationActions.h"

#include <stdexcept>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    std::string requiredString(const json::Value& data, const char* key,
                               const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || !value->isString() || value->string.empty())
            throw ValidationError(std::string(label) + " is required.");
        return value->string;
    }

    class SensitiveString
    {
    public:
        explicit SensitiveString(std::string value) : m_value(std::move(value)) {}
        ~SensitiveString()
        {
            volatile char* bytes = m_value.data();
            for (size_t i = 0; i < m_value.size(); ++i)
                bytes[i] = 0;
        }
        const std::string& value() const { return m_value; }

    private:
        std::string m_value;
    };

    std::string safeUserJson(const User& user)
    {
        std::string permissions = "[";
        bool first = true;
        for (const std::string& permission : user.permissions)
        {
            if (!first)
                permissions += ',';
            first = false;
            permissions += json::quote(permission);
        }
        permissions += ']';
        return "{\"id\":" + std::to_string(user.id) +
               ",\"username\":" + json::quote(user.username) +
               ",\"fullName\":" + json::quote(user.fullName) +
               ",\"role\":" + json::quote(user.role) +
               ",\"email\":" + json::quote(user.email) +
               ",\"permissions\":" + permissions + "}";
    }
}

void installAuthorization(
    MessageHandler& handler, AuthenticationServiceProvider provider)
{
    handler.setAuthorizationHandler(
        [provider](const std::string& action, const json::Value& data)
        {
            if (action == "login" || action == "get_current_session" ||
                action == "logout" || action == "get_app_info")
                return;

            const json::Value* token = data.find("sessionToken");
            if (!token || !token->isString())
                throw std::runtime_error("Authentication required.");
            provider().authorize(token->string, action);
        });
}

void registerAuthenticationActions(
    MessageHandler& handler, AuthenticationServiceProvider provider)
{
    handler.registerAction(
        "login",
        [provider](const json::Value& data) -> std::string
        {
            const std::string username =
                requiredString(data, "username", "Username");
            SensitiveString password(
                requiredString(data, "password", "Password"));
            const LoginResult result =
                provider().login(username, password.value());
            return "{\"sessionToken\":" + json::quote(result.sessionToken) +
                   ",\"user\":" + safeUserJson(result.user) + "}";
        });

    handler.registerAction(
        "get_current_session",
        [provider](const json::Value& data) -> std::string
        {
            const json::Value* token = data.find("sessionToken");
            if (!token || !token->isString())
                throw ValidationError("Authentication required.");
            const User user = provider().requireCurrentUser(token->string);
            return "{\"user\":" + safeUserJson(user) + "}";
        });

    handler.registerAction(
        "logout",
        [provider](const json::Value& data) -> std::string
        {
            const json::Value* token = data.find("sessionToken");
            if (token && token->isString())
                provider().logout(token->string);
            return "{}";
        });

    handler.registerAction(
        "update_my_profile",
        [provider](const json::Value& data) -> std::string
        {
            const std::string token =
                requiredString(data, "sessionToken", "Session");
            const User user = provider().updateMyProfile(
                token, requiredString(data, "fullName", "Full name"),
                data.getString("email").value_or(""));
            return "{\"user\":" + safeUserJson(user) + "}";
        });

    handler.registerAction(
        "change_my_password",
        [provider](const json::Value& data) -> std::string
        {
            SensitiveString currentPassword(
                requiredString(data, "currentPassword", "Current password"));
            SensitiveString newPassword(
                requiredString(data, "newPassword", "New password"));
            provider().changePassword(
                requiredString(data, "sessionToken", "Session"),
                currentPassword.value(), newPassword.value());
            return "{\"changed\":true}";
        });
}
