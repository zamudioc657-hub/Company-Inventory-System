#include "desktop/CategoryActions.h"

#include <cmath>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    std::string toJson(const Category& category)
    {
        return "{\"id\":" + std::to_string(category.id) +
               ",\"name\":" + json::quote(category.name) +
               ",\"description\":" + json::quote(category.description) +
               ",\"active\":" + (category.active ? "true" : "false") +
               ",\"productCount\":" + std::to_string(category.productCount) +
               "}";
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

    Category parseCategory(const json::Value& data)
    {
        Category category;
        category.name = optionalString(data, "name", "Name");
        category.description =
            optionalString(data, "description", "Description");
        return category;
    }
}

void registerCategoryActions(MessageHandler& handler,
                             CategoryServiceProvider provider)
{
    handler.registerAction(
        "list_categories",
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

            std::string out = "{\"categories\":[";
            bool first = true;
            for (const Category& category :
                 provider().listCategories(includeInactive))
            {
                if (!first)
                    out += ',';
                first = false;
                out += toJson(category);
            }
            return out + "]}";
        });

    handler.registerAction(
        "create_category",
        [provider](const json::Value& data) -> std::string
        {
            return toJson(provider().createCategory(parseCategory(data)));
        });

    handler.registerAction(
        "update_category",
        [provider](const json::Value& data) -> std::string
        {
            Category category = parseCategory(data);
            category.id = requiredInt(data, "id", "Category id");
            return toJson(provider().updateCategory(std::move(category)));
        });

    handler.registerAction(
        "deactivate_category",
        [provider](const json::Value& data) -> std::string
        {
            const int id = requiredInt(data, "id", "Category id");
            provider().deactivateCategory(id);
            return "{\"id\":" + std::to_string(id) + "}";
        });
}
