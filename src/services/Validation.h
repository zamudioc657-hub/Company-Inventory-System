#pragma once

#include <cctype>
#include <cmath>
#include <charconv>
#include <initializer_list>
#include <string>

#include "../core/Errors.h"
#include "../core/Json.h"
#include "../core/Util.h"

// Small helpers for checking request bodies. They throw AppError(400) with a
// message that is fine to show to the user.
namespace validate {

inline long long unsignedDecimal(const std::string& value, const char* label) {
    long long n = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, n);
    if (value.empty() || value.front() == '-' || parsed.ec != std::errc{} || parsed.ptr != end)
        throw badRequest(std::string("Invalid ") + label + ".");
    return n;
}

inline void textFields(const Json& body, std::initializer_list<const char*> fields) {
    for (auto key : fields) {
        if (!body.has(key)) continue;
        const auto& value = body.at(key);
        if (!value.isString() || value.str().find('\0') != std::string::npos)
            throw badRequest(std::string(key) + " must be text without null characters.");
    }
}

inline void statusFilter(const std::string& status) {
    if (!status.empty() && status != "active" && status != "inactive")
        throw badRequest("Status must be active or inactive.");
}

inline std::string text(const Json& j, const char* key, const char* label, size_t maxLen, bool required = true) {
    std::string v = util::trim(j.at(key).str());
    if (required && v.empty()) throw badRequest(std::string(label) + " is required.");
    if (v.size() > maxLen)
        throw badRequest(std::string(label) + " is too long (max " + std::to_string(maxLen) + " characters).");
    return v;
}

inline long long whole(const Json& j, const char* key, const char* label, long long min, long long max,
                       bool required = true, long long fallback = 0) {
    const Json& v = j.at(key);
    if (v.isNull() || (v.isString() && util::trim(v.str()).empty())) {
        if (required) throw badRequest(std::string(label) + " is required.");
        return fallback;
    }
    double d = v.number(std::nan(""));
    if (std::isnan(d) || d != std::floor(d)) throw badRequest(std::string(label) + " must be a whole number.");
    if (d < static_cast<double>(min) || d > static_cast<double>(max))
        throw badRequest(std::string(label) + " must be between " + std::to_string(min) + " and " + std::to_string(max) + ".");
    return static_cast<long long>(d);
}

// returns cents
inline long long money(const Json& j, const char* key, const char* label, bool required = true) {
    const Json& v = j.at(key);
    if (v.isNull() || (v.isString() && util::trim(v.str()).empty())) {
        if (required) throw badRequest(std::string(label) + " is required.");
        return 0;
    }
    double d = v.number(std::nan(""));
    if (std::isnan(d)) throw badRequest(std::string(label) + " must be a valid amount.");
    if (d < 0) throw badRequest(std::string(label) + " cannot be negative.");
    if (d > 1000000) throw badRequest(std::string(label) + " is too large.");
    return util::toCents(d);
}

// a contact number: digits, spaces and + - ( ) . only; empty is allowed unless required
inline std::string phone(const Json& j, const char* key, const char* label, bool required = false) {
    std::string v = text(j, key, label, 40, required);
    for (unsigned char c : v)
        if (!(std::isdigit(c) || c == ' ' || c == '+' || c == '-' || c == '(' || c == ')' || c == '.'))
            throw badRequest(std::string(label) + " may only contain digits, spaces and + - ( ) .");
    return v;
}

inline bool simpleToken(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s)
        if (!(std::isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
    return true;
}

}  // namespace validate
