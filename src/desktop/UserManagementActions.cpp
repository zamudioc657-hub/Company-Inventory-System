#include "desktop/UserManagementActions.h"

#include <cmath>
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

    int requiredId(const json::Value& data)
    {
        const json::Value* value = data.find("id");
        if (!value || value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 1 || value->number > 2147483647.0)
            throw ValidationError("A valid user id is required.");
        return static_cast<int>(value->number);
    }

    // Only these fields ever reach the frontend.
    std::string toJson(const UserAccount& account)
    {
        return "{\"id\":" + std::to_string(account.id) +
               ",\"username\":" + json::quote(account.username) +
               ",\"fullName\":" + json::quote(account.fullName) +
               ",\"role\":" + json::quote(account.role) +
               ",\"email\":" + json::quote(account.email) +
               ",\"createdAt\":" + json::quote(account.createdAt) +
               ",\"active\":" + (account.active ? "true" : "false");
    }

    void wipe(std::string& value)
    {
        volatile char* bytes = value.data();
        for (size_t i = 0; i < value.size(); ++i)
            bytes[i] = 0;
    }
}

void registerUserManagementActions(
    MessageHandler& handler, UserManagementServiceProvider provider,
    AuthenticationServiceProvider authentication)
{
    // The actor always comes from the session, never from request fields.
    const auto actor = [authentication](const json::Value& data)
    {
        return authentication().requireCurrentUser(
            requiredString(data, "sessionToken", "Session"));
    };

    handler.registerAction(
        "get_users",
        [provider, actor](const json::Value& data) -> std::string
        {
            const User user = actor(data);
            std::string out = "{\"users\":[";
            bool first = true;
            for (const UserAccount& account : provider().listUsers(user))
            {
                if (!first)
                    out += ',';
                first = false;
                out += toJson(account) + ",\"canManage\":" +
                       (UserManagementService::canManage(user, account)
                            ? "true" : "false") +
                       "}";
            }
            out += "],\"assignableRoles\":[";
            first = true;
            for (const std::string& role : provider().assignableRoles(user))
            {
                if (!first)
                    out += ',';
                first = false;
                out += json::quote(role);
            }
            return out + "]}";
        });

    handler.registerAction(
        "create_user",
        [provider, actor](const json::Value& data) -> std::string
        {
            const User user = actor(data);
            NewUser request;
            request.username = requiredString(data, "username", "Username");
            request.fullName = requiredString(data, "fullName", "Full name");
            request.role = requiredString(data, "role", "Role");
            request.password = requiredString(data, "password", "Password");
            request.email = data.getString("email").value_or("");
            try
            {
                const UserAccount created =
                    provider().createUser(user, request);
                wipe(request.password);
                return toJson(created) + "}";
            }
            catch (...)
            {
                wipe(request.password);
                throw;
            }
        });

    handler.registerAction(
        "update_user",
        [provider, actor](const json::Value& data) -> std::string
        {
            return toJson(provider().updateUser(
                       actor(data), requiredId(data),
                       requiredString(data, "fullName", "Full name"),
                       data.getString("email").value_or(""))) +
                   "}";
        });

    handler.registerAction(
        "deactivate_user",
        [provider, actor](const json::Value& data) -> std::string
        {
            const int id = requiredId(data);
            provider().deactivateUser(actor(data), id);
            return "{\"id\":" + std::to_string(id) + "}";
        });

    handler.registerAction(
        "activate_user",
        [provider, actor](const json::Value& data) -> std::string
        {
            const int id = requiredId(data);
            provider().activateUser(actor(data), id);
            return "{\"id\":" + std::to_string(id) + "}";
        });

    handler.registerAction(
        "assign_user_role",
        [provider, actor](const json::Value& data) -> std::string
        {
            const User user = actor(data);
            const int id = requiredId(data);
            std::string previousRole;
            for (const UserAccount& account : provider().listUsers(user))
            {
                if (account.id == id)
                {
                    previousRole = account.role;
                    break;
                }
            }
            const UserAccount updated = provider().assignRole(
                user, id, requiredString(data, "role", "Role"));
            return toJson(updated) + ",\"previousRole\":" +
                   json::quote(previousRole) + "}";
        });

    handler.registerAction(
        "get_role_permissions",
        [provider, actor](const json::Value& data) -> std::string
        {
            const User user = actor(data);
            std::string out = "{\"roles\":[";
            bool firstRole = true;
            for (const auto& [role, permissions] :
                 provider().rolePermissions(user))
            {
                if (!firstRole)
                    out += ',';
                firstRole = false;
                out += "{\"role\":" + json::quote(role) +
                       ",\"permissions\":[";
                bool firstPermission = true;
                for (const std::string& permission : permissions)
                {
                    if (!firstPermission)
                        out += ',';
                    firstPermission = false;
                    out += json::quote(permission);
                }
                out += "]}";
            }
            return out + "]}";
        });

    handler.registerAction(
        "set_role_permissions",
        [provider, actor](const json::Value& data) -> std::string
        {
            const User user = actor(data);
            const std::string role =
                requiredString(data, "role", "Role");
            std::vector<std::string> previousPermissions;
            for (const auto& [existingRole, permissions] :
                 provider().rolePermissions(user))
            {
                if (existingRole == role)
                {
                    previousPermissions = permissions;
                    break;
                }
            }
            const json::Value* values = data.find("permissions");
            if (!values || values->type != json::Value::Type::Array)
                throw ValidationError("A permission list is required.");
            std::vector<std::string> permissions;
            for (const json::Value& value : values->array)
            {
                if (!value.isString())
                    throw ValidationError("Invalid permission.");
                permissions.push_back(value.string);
            }
            provider().updateRolePermissions(user, role, permissions);

            std::vector<std::string> newPermissions;
            for (const auto& [updatedRole, values] :
                 provider().rolePermissions(user))
            {
                if (updatedRole == role)
                {
                    newPermissions = values;
                    break;
                }
            }
            const auto permissionsJson = [](const std::vector<std::string>& list)
            {
                std::string result = "[";
                bool first = true;
                for (const std::string& permission : list)
                {
                    if (!first)
                        result += ',';
                    first = false;
                    result += json::quote(permission);
                }
                return result + "]";
            };
            return "{\"saved\":true,\"role\":" + json::quote(role) +
                   ",\"previousPermissions\":" +
                   permissionsJson(previousPermissions) +
                   ",\"newPermissions\":" +
                   permissionsJson(newPermissions) + "}";
        });
}
