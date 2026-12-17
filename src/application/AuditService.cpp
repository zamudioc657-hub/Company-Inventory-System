#include "application/AuditService.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <utility>

#include "desktop/Json.h"

namespace
{
    struct EventDefinition
    {
        const char* eventName;
        const char* entityType;
        const char* description;
        const char* requestIdKey;
    };

    const std::map<std::string, EventDefinition>& eventDefinitions()
    {
        static const std::map<std::string, EventDefinition> definitions{
            {"login", {"user.login", "user", "User signed in", nullptr}},
            {"logout", {"user.logout", "user", "User signed out", nullptr}},
            {"access_denied", {"access.denied", "action",
                               "Access denied for a protected action", nullptr}},
            {"update_my_profile", {"user.profile.update", "user",
                                   "Updated own profile", nullptr}},
            {"change_my_password", {"user.password.change", "user",
                                    "Changed account password", nullptr}},
            {"create_user", {"user.create", "user",
                             "Created user account", nullptr}},
            {"update_user", {"user.update", "user",
                             "Updated user account", "id"}},
            {"deactivate_user", {"user.deactivate", "user",
                                 "Deactivated user account", "id"}},
            {"assign_user_role", {"user.role.assign", "user",
                                  "Assigned user role", "id"}},
            {"create_product", {"product.create", "product",
                                "Created product", nullptr}},
            {"update_product", {"product.update", "product",
                                "Updated product", "id"}},
            {"deactivate_product", {"product.deactivate", "product",
                                    "Deactivated product", "id"}},
            {"activate_product", {"product.activate", "product",
                                  "Reactivated product", "id"}},
            {"create_category", {"category.create", "category",
                                 "Created category", nullptr}},
            {"update_category", {"category.update", "category",
                                 "Updated category", "id"}},
            {"deactivate_category", {"category.deactivate", "category",
                                     "Deactivated category", "id"}},
            {"create_supplier", {"supplier.create", "supplier",
                                 "Created supplier", nullptr}},
            {"update_supplier", {"supplier.update", "supplier",
                                 "Updated supplier", "id"}},
            {"deactivate_supplier", {"supplier.deactivate", "supplier",
                                     "Deactivated supplier", "id"}},
            {"activate_user", {"user.activate", "user",
                               "Activated user account", "id"}},
            {"record_stock_movement", {"inventory.movement", "stock_movement",
                                       "Recorded inventory movement", nullptr}},
            {"create_customer", {"customer.create", "customer",
                                 "Registered customer", nullptr}},
            {"update_customer_verification",
             {"customer.verification.update", "customer",
              "Updated customer identification check", "customerId"}},
            {"update_customer_membership",
             {"customer.membership.update", "customer",
              "Updated customer membership", "customerId"}},
            {"create_customer_transaction",
             {"customer.transaction.create", "customer_transaction",
              "Recorded customer sale, service or rental", nullptr}},
            {"update_customer_transaction_status",
             {"customer.transaction.status.update", "customer_transaction",
              "Updated customer transaction status", "transactionId"}},
            {"record_customer_payment",
             {"customer.payment.create", "customer_payment",
              "Recorded customer payment or refund", nullptr}},
            {"update_customer_payment_status",
             {"customer.payment.status.update", "customer_payment",
              "Updated customer payment status", "paymentId"}},
            {"create_firearm", {"firearm.register", "firearm",
                                "Registered an individual firearm", nullptr}},
            {"update_firearm", {"firearm.details.update", "firearm",
                                "Updated firearm registry details", "id"}},
            {"record_firearm_custody", {"firearm.custody.change", "firearm",
                                        "Changed firearm custody", "id"}},
            {"record_firearm_status", {"firearm.status.change", "firearm",
                                       "Changed firearm status", "id"}},
            {"record_firearm_inspection", {"firearm.inspection.record",
                                           "firearm",
                                           "Recorded firearm inspection",
                                           "id"}},
            {"record_firearm_maintenance", {"firearm.maintenance.record",
                                            "firearm",
                                            "Recorded firearm maintenance",
                                            "id"}},
            {"clear_firearm_service", {"firearm.service.clear", "firearm",
                                       "Cleared firearm for return to service",
                                       "id"}},
            {"transfer_firearm", {"firearm.transfer", "firearm",
                                  "Transferred firearm ownership", "id"}},
            {"dispose_firearm", {"firearm.dispose", "firearm",
                                 "Disposed firearm", "id"}},
            {"issue_firearm", {"firearm.issue", "firearm",
                               "Issued firearm to recipient", "id"}},
            {"return_firearm", {"firearm.return", "firearm",
                                "Recorded firearm return", "id"}},
            {"create_assignment", {"assignment.create", "assignment",
                                   "Created record assignment", nullptr}},
            {"cancel_assignment", {"assignment.cancel", "assignment",
                                   "Cancelled record assignment", "id"}},
            {"review_stock_count", {"stock_count.review", "assignment",
                                    "Reviewed stock count", "id"}},
            {"start_assignment", {"assignment.start", "assignment",
                                  "Started assigned work", "id"}},
            {"complete_assignment", {"assignment.complete", "assignment",
                                     "Completed assigned work", "id"}},
            {"create_backup", {"system.backup.create", "backup",
                               "Created database backup", nullptr}},
            {"restore_backup", {"system.backup.restore", "backup",
                                "Restored database backup", "fileName"}},
            {"update_system_settings", {"system.settings.update", "system",
                                        "Updated general system settings",
                                        nullptr}},
            {"set_role_permissions", {"role.permissions.update", "role",
                                      "Updated role permissions", "role"}},
            {"update_system_preferences", {"system.preferences.update",
                                           "system",
                                           "Updated system preferences",
                                           nullptr}}
        };
        return definitions;
    }

    std::string identifier(const json::Value* value)
    {
        if (!value)
            return {};
        if (value->type == json::Value::Type::String)
            return value->string;
        if (value->type == json::Value::Type::Number &&
            std::isfinite(value->number) &&
            value->number >= 0 &&
            value->number <= 9007199254740991.0 &&
            value->number == std::floor(value->number))
            return std::to_string(static_cast<unsigned long long>(value->number));
        return {};
    }

    std::string responseId(const std::string& resultJson)
    {
        const auto result = json::parse(resultJson);
        if (!result)
            return {};
        const std::string id = identifier(result->find("id"));
        return id.empty()
                   ? result->getString("fileName").value_or("")
                   : id;
    }

    std::string permissionList(const json::Value* value)
    {
        if (!value || value->type != json::Value::Type::Array)
            return {};

        std::ostringstream result;
        bool first = true;
        for (const json::Value& permission : value->array)
        {
            if (!permission.isString())
                return {};
            if (!first)
                result << ", ";
            first = false;
            result << permission.string;
        }
        return result.str();
    }
}

AuditService::AuditService(IAuditRepository& repository)
    : m_repository(repository)
{
}

void AuditService::recordAction(int actorUserId, const std::string& action,
                                const json::Value& request,
                                const std::string& resultJson)
{
    const auto definition = eventDefinitions().find(action);
    if (definition == eventDefinitions().end())
        return;

    AuditEntry entry;
    entry.actorUserId = actorUserId;
    entry.action = definition->second.eventName;
    entry.entityType = definition->second.entityType;
    entry.description = definition->second.description;

    if (action == "change_my_password")
    {
        const auto result = json::parse(resultJson);
        const json::Value* failed =
            result ? result->find("actionFailed") : nullptr;
        if (failed && failed->type == json::Value::Type::Bool &&
            failed->boolean)
        {
            entry.action = "user.password.change.failed";
            entry.description = "Failed account password change";
        }
    }

    if (action == "login" || action == "logout" ||
        action == "update_my_profile" || action == "change_my_password")
        entry.entityId = std::to_string(actorUserId);
    else if (action == "update_system_settings")
        entry.entityId = "general";
    else if (action == "access_denied")
    {
        const auto result = json::parse(resultJson);
        entry.entityId = result
            ? result->getString("action").value_or("")
            : "";
    }
    else if (definition->second.requestIdKey)
        entry.entityId =
            identifier(request.find(definition->second.requestIdKey));
    else
        entry.entityId = responseId(resultJson);

    if (action == "deactivate_user" || action == "deactivate_product" ||
        action == "deactivate_category" || action == "deactivate_supplier")
    {
        entry.previousValue = "Active";
        entry.newValue = "Inactive";
    }
    else if (action == "activate_user" || action == "activate_product")
    {
        entry.previousValue = "Inactive";
        entry.newValue = "Active";
    }
    else if (action == "assign_user_role")
    {
        const auto result = json::parse(resultJson);
        if (result)
        {
            entry.previousValue =
                result->getString("previousRole").value_or("");
            entry.newValue = result->getString("role").value_or("");
        }
    }
    else if (action == "set_role_permissions")
    {
        const auto result = json::parse(resultJson);
        if (result)
        {
            entry.previousValue =
                permissionList(result->find("previousPermissions"));
            entry.newValue =
                permissionList(result->find("newPermissions"));
        }
    }
    else if (action == "update_customer_verification" ||
             action == "update_customer_membership" ||
             action == "update_customer_transaction_status" ||
             action == "update_customer_payment_status")
    {
        const auto result = json::parse(resultJson);
        if (result)
        {
            const char* key = "status";
            if (action == "update_customer_verification")
                key = "verificationStatus";
            else if (action == "update_customer_membership")
                key = "membershipStatus";
            entry.newValue = result->getString(key).value_or("");
        }
    }

    m_repository.add(entry);
}

std::vector<AuditEntry> AuditService::listRecent(int limit)
{
    return m_repository.listRecent(std::clamp(limit, 1, 500));
}
