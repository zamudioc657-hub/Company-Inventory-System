#include "desktop/SupplierActions.h"

#include <cmath>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    std::string toJson(const Supplier& supplier)
    {
        return "{\"id\":" + std::to_string(supplier.id) +
               ",\"name\":" + json::quote(supplier.name) +
               ",\"contactName\":" + json::quote(supplier.contactName) +
               ",\"email\":" + json::quote(supplier.email) +
               ",\"phone\":" + json::quote(supplier.phone) +
               ",\"address\":" + json::quote(supplier.address) +
               ",\"active\":" + (supplier.active ? "true" : "false") + "}";
    }

    std::optional<int> optionalInt(const json::Value& data, const char* key,
                                   const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return std::nullopt;
        if (value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < -2147483648.0 ||
            value->number > 2147483647.0)
            throw ValidationError(std::string(label) +
                                  " must be a whole number.");
        return static_cast<int>(value->number);
    }

    int requiredInt(const json::Value& data, const char* key,
                    const char* label)
    {
        const auto value = optionalInt(data, key, label);
        if (!value)
            throw ValidationError(std::string(label) + " is required.");
        return *value;
    }

    std::string optionalString(const json::Value& data, const char* key,
                               const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return {};
        if (!value->isString())
            throw ValidationError(std::string(label) + " must be text.");
        return value->string;
    }

    Supplier parseSupplier(const json::Value& data)
    {
        Supplier supplier;
        supplier.name = optionalString(data, "name", "Name");
        supplier.contactName =
            optionalString(data, "contactName", "Contact name");
        supplier.email = optionalString(data, "email", "Email");
        supplier.phone = optionalString(data, "phone", "Phone");
        supplier.address = optionalString(data, "address", "Address");
        return supplier;
    }
}

void registerSupplierActions(MessageHandler& handler,
                             SupplierServiceProvider provider)
{
    handler.registerAction(
        "list_suppliers",
        [provider](const json::Value& data) -> std::string
        {
            bool includeInactive = true;
            if (const json::Value* value = data.find("includeInactive"))
            {
                if (value->type != json::Value::Type::Bool)
                    throw ValidationError(
                        "'includeInactive' must be true or false.");
                includeInactive = value->boolean;
            }

            std::string out = "{\"suppliers\":[";
            bool first = true;
            for (const Supplier& supplier :
                 provider().listSuppliers(includeInactive))
            {
                if (!first)
                    out += ',';
                first = false;
                out += toJson(supplier);
            }
            return out + "]}";
        });

    handler.registerAction(
        "get_supplier",
        [provider](const json::Value& data) -> std::string
        {
            return toJson(provider().getSupplier(
                requiredInt(data, "id", "Supplier id")));
        });

    handler.registerAction(
        "create_supplier",
        [provider](const json::Value& data) -> std::string
        {
            return toJson(provider().createSupplier(parseSupplier(data)));
        });

    handler.registerAction(
        "update_supplier",
        [provider](const json::Value& data) -> std::string
        {
            Supplier supplier = parseSupplier(data);
            supplier.id = requiredInt(data, "id", "Supplier id");
            return toJson(provider().updateSupplier(std::move(supplier)));
        });

    handler.registerAction(
        "deactivate_supplier",
        [provider](const json::Value& data) -> std::string
        {
            const int id = requiredInt(data, "id", "Supplier id");
            provider().deactivateSupplier(id);
            return "{\"id\":" + std::to_string(id) + "}";
        });
}
