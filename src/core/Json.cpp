#include "Json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

const Json kNull;

void escapeTo(const std::string& s, std::string& out) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else out += static_cast<char>(c);
        }
    }
    out += '"';
}

void appendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

class Parser {
public:
    explicit Parser(const std::string& t) : s_(t) {}

    Json parseDocument() {
        Json v = parseValue(0);
        skipWs();
        if (pos_ != s_.size()) fail("unexpected trailing characters");
        return v;
    }

private:
    [[noreturn]] void fail(const std::string& m) const {
        throw JsonError("Invalid JSON: " + m + " at position " + std::to_string(pos_));
    }

    void skipWs() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\n' || s_[pos_] == '\r' || s_[pos_] == '\t')) ++pos_;
    }

    char peek() {
        skipWs();
        if (pos_ >= s_.size()) fail("unexpected end");
        return s_[pos_];
    }

    bool consumeWord(const char* w) {
        size_t n = std::char_traits<char>::length(w);
        if (s_.compare(pos_, n, w) == 0) { pos_ += n; return true; }
        return false;
    }

    Json parseValue(int depth) {
        if (depth > 64) fail("nesting too deep");
        char c = peek();
        if (c == '{') return parseObject(depth);
        if (c == '[') return parseArray(depth);
        if (c == '"') return Json(parseString());
        if (c == 't') { if (consumeWord("true")) return Json(true); fail("bad literal"); }
        if (c == 'f') { if (consumeWord("false")) return Json(false); fail("bad literal"); }
        if (c == 'n') { if (consumeWord("null")) return Json(); fail("bad literal"); }
        return parseNumber();
    }

    Json parseObject(int depth) {
        Json obj = Json::object();
        ++pos_;
        if (peek() == '}') { ++pos_; return obj; }
        while (true) {
            if (peek() != '"') fail("expected string key");
            std::string key = parseString();
            if (peek() != ':') fail("expected ':'");
            ++pos_;
            obj[key] = parseValue(depth + 1);
            char c = peek();
            ++pos_;
            if (c == '}') break;
            if (c != ',') fail("expected ',' or '}'");
        }
        return obj;
    }

    Json parseArray(int depth) {
        Json arr = Json::array();
        ++pos_;
        if (peek() == ']') { ++pos_; return arr; }
        while (true) {
            arr.push(parseValue(depth + 1));
            char c = peek();
            ++pos_;
            if (c == ']') break;
            if (c != ',') fail("expected ',' or ']'");
        }
        return arr;
    }

    unsigned parseHex4() {
        if (pos_ + 4 > s_.size()) fail("bad unicode escape");
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else fail("bad unicode escape");
        }
        return v;
    }

    std::string parseString() {
        ++pos_;  // opening quote
        std::string out;
        while (true) {
            if (pos_ >= s_.size()) fail("unterminated string");
            char c = s_[pos_++];
            if (c == '"') break;
            if (c != '\\') { out += c; continue; }
            if (pos_ >= s_.size()) fail("bad escape");
            char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = parseHex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF && s_.compare(pos_, 2, "\\u") == 0) {
                        pos_ += 2;
                        unsigned lo = parseHex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: fail("bad escape");
            }
        }
        return out;
    }

    Json parseNumber() {
        size_t start = pos_;
        if (pos_ < s_.size() && (s_[pos_] == '-' || s_[pos_] == '+')) ++pos_;
        while (pos_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[pos_])) || s_[pos_] == '.' ||
                                    s_[pos_] == 'e' || s_[pos_] == 'E' || s_[pos_] == '-' || s_[pos_] == '+'))
            ++pos_;
        if (start == pos_) fail("unexpected character");
        std::string tok = s_.substr(start, pos_ - start);
        char* end = nullptr;
        double v = std::strtod(tok.c_str(), &end);
        if (*end != '\0') fail("bad number");
        return Json(v);
    }

    const std::string& s_;
    size_t pos_ = 0;
};

}  // namespace

Json& Json::operator[](const std::string& key) {
    if (type_ == Type::Null) type_ = Type::Object;
    if (type_ != Type::Object) throw JsonError("not an object");
    for (auto& kv : obj_)
        if (kv.first == key) return kv.second;
    obj_.emplace_back(key, Json());
    return obj_.back().second;
}

const Json& Json::at(const std::string& key) const {
    if (type_ != Type::Object) return kNull;
    for (const auto& kv : obj_)
        if (kv.first == key) return kv.second;
    return kNull;
}

bool Json::has(const std::string& key) const {
    if (type_ != Type::Object) return false;
    for (const auto& kv : obj_)
        if (kv.first == key) return true;
    return false;
}

void Json::push(Json v) {
    if (type_ == Type::Null) type_ = Type::Array;
    if (type_ != Type::Array) throw JsonError("not an array");
    arr_.push_back(std::move(v));
}

const Json& Json::at(size_t i) const {
    if (type_ != Type::Array || i >= arr_.size()) return kNull;
    return arr_[i];
}

std::string Json::str(const std::string& fallback) const {
    switch (type_) {
        case Type::String: return str_;
        case Type::Number: {
            char buf[48];
            if (std::floor(num_) == num_ && std::fabs(num_) < 1e15) std::snprintf(buf, sizeof buf, "%.0f", num_);
            else std::snprintf(buf, sizeof buf, "%.15g", num_);
            return buf;
        }
        case Type::Bool: return bool_ ? "true" : "false";
        default: return fallback;
    }
}

long long Json::integer(long long fallback) const {
    if (type_ == Type::Number) return std::llround(num_);
    if (type_ == Type::String) {
        char* end = nullptr;
        long long v = std::strtoll(str_.c_str(), &end, 10);
        if (end != str_.c_str() && *end == '\0') return v;
    }
    return fallback;
}

double Json::number(double fallback) const {
    if (type_ == Type::Number) return num_;
    if (type_ == Type::String) {
        char* end = nullptr;
        double v = std::strtod(str_.c_str(), &end);
        if (end != str_.c_str() && *end == '\0') return v;
    }
    return fallback;
}

bool Json::boolean(bool fallback) const {
    if (type_ == Type::Bool) return bool_;
    return fallback;
}

void Json::dumpTo(std::string& out) const {
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: out += str(); break;
        case Type::String: escapeTo(str_, out); break;
        case Type::Array:
            out += '[';
            for (size_t i = 0; i < arr_.size(); ++i) {
                if (i) out += ',';
                arr_[i].dumpTo(out);
            }
            out += ']';
            break;
        case Type::Object:
            out += '{';
            for (size_t i = 0; i < obj_.size(); ++i) {
                if (i) out += ',';
                escapeTo(obj_[i].first, out);
                out += ':';
                obj_[i].second.dumpTo(out);
            }
            out += '}';
            break;
    }
}

std::string Json::dump() const {
    std::string out;
    dumpTo(out);
    return out;
}

Json Json::parse(const std::string& text) {
    Parser p(text);
    return p.parseDocument();
}
