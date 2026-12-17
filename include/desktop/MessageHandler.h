#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "desktop/Json.h"

// Receives raw JSON messages from JavaScript, validates them, dispatches to a
// registered action handler (which should call an application service), and
// returns a JSON response string.
//
// Request : { "id": "<string>", "action": "<string>", "data": { ... } }
// Response: { "id": "<same id>", "ok": true,  "data": <json> }
//           { "id": "<same id>", "ok": false, "error": "<message>" }
class MessageHandler
{
public:
    // Returns the JSON text for the "data" field of a successful response.
    // Throw std::exception to report an error to JavaScript.
    using ActionHandler = std::function<std::string(const json::Value& data)>;
    using AuthorizationHandler =
        std::function<void(const std::string& action,
                           const json::Value& data)>;
    using AuditActorResolver =
        std::function<std::optional<int>(const json::Value& data)>;
    using AuditHandler =
        std::function<void(const std::string& action,
                           const json::Value& data,
                           const std::string& resultJson,
                           std::optional<int> actorUserId)>;
    using PostActionHandler =
        std::function<void(const std::string& action,
                           const json::Value& data,
                           const std::string& resultJson,
                           std::optional<int> actorUserId)>;
    using DiagnosticHandler =
        std::function<void(const std::string& event)>;

    void registerAction(const std::string& action, ActionHandler handler);
    // Adds an alternative name for an already-registered action. Authorization
    // and auditing always use the canonical name. Throws std::logic_error if
    // the target is missing or the alias name is taken.
    void registerAlias(const std::string& alias, const std::string& action);
    void setAuthorizationHandler(AuthorizationHandler handler);
    void setAuditActorResolver(AuditActorResolver resolver);
    void setAuditHandler(AuditHandler handler);
    void setPostActionHandler(PostActionHandler handler);
    void setDiagnosticHandler(DiagnosticHandler handler);

    std::string handle(const std::string& rawJson) const;
    // Every name a request can use: registered actions, then aliases.
    std::vector<std::string> actionNames() const;

private:
    std::map<std::string, ActionHandler> m_actions;
    std::map<std::string, std::string> m_aliases;
    AuthorizationHandler m_authorizationHandler;
    AuditActorResolver m_auditActorResolver;
    AuditHandler m_auditHandler;
    PostActionHandler m_postActionHandler;
    DiagnosticHandler m_diagnosticHandler;
};
