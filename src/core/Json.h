#pragma once

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

class JsonError : public std::runtime_error {
public:
    explicit JsonError(const std::string& m) : std::runtime_error(m) {}
};

// Small JSON value type. Enough for our API payloads, nothing fancy.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool v) : type_(Type::Bool), bool_(v) {}
    Json(int v) : type_(Type::Number), num_(v) {}
    Json(long long v) : type_(Type::Number), num_(static_cast<double>(v)) {}
    Json(double v) : type_(Type::Number), num_(v) {}
    Json(const char* v) : type_(Type::String), str_(v) {}
    Json(std::string v) : type_(Type::String), str_(std::move(v)) {}

    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }
    bool isString() const { return type_ == Type::String; }
    bool isNumber() const { return type_ == Type::Number; }

    // object
    Json& operator[](const std::string& key);
    const Json& at(const std::string& key) const;  // null json if missing
    bool has(const std::string& key) const;
    const std::vector<std::pair<std::string, Json>>& members() const { return obj_; }

    // array
    void push(Json v);
    size_t size() const { return type_ == Type::Array ? arr_.size() : obj_.size(); }
    const Json& at(size_t i) const;
    const std::vector<Json>& items() const { return arr_; }

    // lenient getters
    std::string str(const std::string& fallback = "") const;
    long long integer(long long fallback = 0) const;
    double number(double fallback = 0) const;
    bool boolean(bool fallback = false) const;

    std::string dump() const;
    static Json parse(const std::string& text);

private:
    void dumpTo(std::string& out) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    std::vector<Json> arr_;
    std::vector<std::pair<std::string, Json>> obj_;
};
