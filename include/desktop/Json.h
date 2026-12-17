#pragma once

// Minimal JSON reader/writer helpers for the native <-> WebView2 bridge.

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace json
{
    struct Value
    {
        enum class Type { Null, Bool, Number, String, Array, Object };

        Type type = Type::Null;
        bool boolean = false;
        double number = 0;
        std::string string;
        std::vector<Value> array;
        std::map<std::string, Value> object;

        bool isObject() const { return type == Type::Object; }
        bool isString() const { return type == Type::String; }

        const Value* find(const std::string& key) const
        {
            if (type != Type::Object)
                return nullptr;
            auto it = object.find(key);
            return it == object.end() ? nullptr : &it->second;
        }

        std::optional<std::string> getString(const std::string& key) const
        {
            const Value* v = find(key);
            if (!v || v->type != Type::String)
                return std::nullopt;
            return v->string;
        }
    };

    // Returns nullopt on malformed input.
    std::optional<Value> parse(const std::string& text);

    // Escapes and quotes a string as a JSON string literal.
    std::string quote(const std::string& text);
}
