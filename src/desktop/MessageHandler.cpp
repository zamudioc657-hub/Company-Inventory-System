#include "desktop/MessageHandler.h"

#include <exception>
#include <stdexcept>

namespace
{
    void clearSensitiveValue(json::Value& value)
    {
        volatile char* bytes = value.string.data();
        for (size_t i = 0; i < value.string.size(); ++i)
            bytes[i] = 0;
        value.string.clear();
        value.type = json::Value::Type::Null;
    }

    class PasswordWiper
    {
    public:
        explicit PasswordWiper(json::Value* requestData)
            : m_requestData(requestData)
        {
        }

        ~PasswordWiper()
        {
            if (!m_requestData)
                return;
            for (const char* key : {"password", "currentPassword",
                                    "newPassword"})
            {
                auto it = m_requestData->object.find(key);
                if (it != m_requestData->object.end() &&
                    it->second.type == json::Value::Type::String)
                    clearSensitiveValue(it->second);
            }
        }

    private:
        json::Value* m_requestData;
    };

    std::string failure(const std::string& id, const std::string& error)
    {
        return "{\"id\":" + json::quote(id) +
               ",\"ok\":false,\"error\":" + json::quote(error) + "}";
    }

    constexpr size_t kMaxMessageBytes = 1024 * 1024;
    constexpr size_t kMaxActionNameLength = 100;

    // Action names are a closed vocabulary: letters, digits, '_' and '.'.
    bool isValidActionName(const std::string& name)
    {
        if (name.empty() || name.size() > kMaxActionNameLength)
            return false;
        for (const unsigned char c : name)
        {
            const bool allowed = (c >= 'a' && c <= 'z') ||
                                 (c >= 'A' && c <= 'Z') ||
                                 (c >= '0' && c <= '9') || c == '_' ||
                                 c == '.';
            if (!allowed)
                return false;
        }
        return true;
    }
}

void MessageHandler::registerAction(const std::string& action,
                                    ActionHandler handler)
{
    m_actions[action] = std::move(handler);
}

void MessageHandler::registerAlias(const std::string& alias,
                                   const std::string& action)
{
    if (!isValidActionName(alias))
        throw std::logic_error("Invalid action alias: " + alias);
    if (m_actions.find(action) == m_actions.end())
        throw std::logic_error("Alias target is not registered: " + action);
    if (m_actions.find(alias) != m_actions.end() ||
        m_aliases.find(alias) != m_aliases.end())
        throw std::logic_error("Action name already in use: " + alias);
    m_aliases[alias] = action;
}

std::vector<std::string> MessageHandler::actionNames() const
{
    std::vector<std::string> names;
    for (const auto& [name, handler] : m_actions)
        names.push_back(name);
    for (const auto& [alias, action] : m_aliases)
        names.push_back(alias);
    return names;
}

void MessageHandler::setAuthorizationHandler(AuthorizationHandler handler)
{
    m_authorizationHandler = std::move(handler);
}

void MessageHandler::setAuditActorResolver(AuditActorResolver resolver)
{
    m_auditActorResolver = std::move(resolver);
}

void MessageHandler::setAuditHandler(AuditHandler handler)
{
    m_auditHandler = std::move(handler);
}

void MessageHandler::setPostActionHandler(PostActionHandler handler)
{
    m_postActionHandler = std::move(handler);
}

void MessageHandler::setDiagnosticHandler(DiagnosticHandler handler)
{
    m_diagnosticHandler = std::move(handler);
}

std::string MessageHandler::handle(const std::string& rawJson) const
{
    if (rawJson.size() > kMaxMessageBytes)
        return failure("", "Message too large.");

    auto parsed = json::parse(rawJson);
    if (!parsed || !parsed->isObject())
        return failure("", "Malformed message: expected a JSON object.");

    const std::string id = parsed->getString("id").value_or("");

    auto action = parsed->getString("action");
    if (!action || action->empty())
        return failure(id, "Missing or invalid 'action'.");

    if (!isValidActionName(*action))
        return failure(id, "Invalid 'action'.");

    // Namespaced names (e.g. "users.list") resolve to the canonical action
    // before authorization, auditing and dispatch, so permissions and audit
    // entries are identical whichever name the frontend used.
    const auto alias = m_aliases.find(*action);
    if (alias != m_aliases.end())
        *action = alias->second;

    auto it = m_actions.find(*action);
    if (it == m_actions.end())
        return failure(id, "Unknown action: " + *action);

    static const json::Value emptyData{json::Value::Type::Object};
    json::Value* data = nullptr;
    auto dataIt = parsed->object.find("data");
    if (dataIt != parsed->object.end())
        data = &dataIt->second;
    if (data && !data->isObject())
        return failure(id, "'data' must be an object.");

    PasswordWiper passwordWiper(data);
    std::optional<int> actorUserId;
    try
    {
        actorUserId =
            m_auditActorResolver
                ? m_auditActorResolver(data ? *data : emptyData)
                : std::nullopt;
        if (m_authorizationHandler)
        {
            try
            {
                m_authorizationHandler(*action, data ? *data : emptyData);
            }
            catch (const std::exception& ex)
            {
                if (m_auditHandler && actorUserId &&
                    std::string(ex.what()) ==
                        "You are not authorized to perform this action.")
                {
                    try
                    {
                        m_auditHandler(
                            "access_denied", data ? *data : emptyData,
                            "{\"action\":" + json::quote(*action) + "}",
                            actorUserId);
                    }
                    catch (...)
                    {
                        if (m_diagnosticHandler)
                            m_diagnosticHandler(
                                "audit_write_failed action=access_denied");
                    }
                }
                throw;
            }
        }
        std::string result = it->second(data ? *data : emptyData);
        if (result.empty())
            result = "null";
        std::string followUpError;
        if (m_auditHandler)
        {
            try
            {
                m_auditHandler(*action, data ? *data : emptyData, result,
                               actorUserId);
            }
            catch (const std::exception& ex)
            {
                if (m_diagnosticHandler)
                    m_diagnosticHandler("audit_write_failed action=" + *action);
                followUpError =
                    std::string("audit logging failed: ") + ex.what();
            }
            catch (...)
            {
                if (m_diagnosticHandler)
                    m_diagnosticHandler("audit_write_failed action=" + *action);
                followUpError = "audit logging failed.";
            }
        }
        if (m_postActionHandler)
        {
            try
            {
                m_postActionHandler(*action, data ? *data : emptyData, result,
                                    actorUserId);
            }
            catch (const std::exception& ex)
            {
                if (m_diagnosticHandler)
                    m_diagnosticHandler(
                        "post_action_failed action=" + *action);
                if (!followUpError.empty())
                    followUpError += " ";
                followUpError +=
                    std::string("follow-up processing failed: ") + ex.what();
            }
            catch (...)
            {
                if (m_diagnosticHandler)
                    m_diagnosticHandler(
                        "post_action_failed action=" + *action);
                if (!followUpError.empty())
                    followUpError += " ";
                followUpError += "follow-up processing failed.";
            }
        }
        if (!followUpError.empty())
            return "{\"id\":" + json::quote(id) +
                   ",\"ok\":false,\"actionCompleted\":true,\"error\":" +
                   json::quote("Action completed, but " + followUpError) +
                   "}";
        return "{\"id\":" + json::quote(id) +
               ",\"ok\":true,\"data\":" + result + "}";
    }
    catch (const std::exception& ex)
    {
        if (*action == "change_my_password" && m_auditHandler &&
            actorUserId)
        {
            try
            {
                m_auditHandler(*action, data ? *data : emptyData,
                               R"({"actionFailed":true})", actorUserId);
            }
            catch (...)
            {
                if (m_diagnosticHandler)
                    m_diagnosticHandler(
                        "audit_write_failed action=change_my_password");
            }
        }
        if (m_diagnosticHandler)
            m_diagnosticHandler("action_failed action=" + *action);
        return failure(id, ex.what());
    }
    catch (...)
    {
        if (*action == "change_my_password" && m_auditHandler &&
            actorUserId)
        {
            try
            {
                m_auditHandler(*action, data ? *data : emptyData,
                               R"({"actionFailed":true})", actorUserId);
            }
            catch (...)
            {
                if (m_diagnosticHandler)
                    m_diagnosticHandler(
                        "audit_write_failed action=change_my_password");
            }
        }
        if (m_diagnosticHandler)
            m_diagnosticHandler("action_failed action=" + *action);
        return failure(id, "Unexpected error.");
    }
}
