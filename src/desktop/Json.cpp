#include "desktop/Json.h"

#include <cstdio>
#include <cstdlib>

namespace json
{
    namespace
    {
        class Parser
        {
        public:
            explicit Parser(const std::string& s) : m_s(s) {}

            std::optional<Value> run()
            {
                Value v;
                if (!parseValue(v, 0))
                    return std::nullopt;
                skipWs();
                if (m_i != m_s.size())
                    return std::nullopt;
                return v;
            }

        private:
            const std::string& m_s;
            size_t m_i = 0;

            void skipWs()
            {
                while (m_i < m_s.size() &&
                       (m_s[m_i] == ' ' || m_s[m_i] == '\t' ||
                        m_s[m_i] == '\n' || m_s[m_i] == '\r'))
                    ++m_i;
            }

            bool literal(const char* word)
            {
                size_t n = std::char_traits<char>::length(word);
                if (m_s.compare(m_i, n, word) != 0)
                    return false;
                m_i += n;
                return true;
            }

            static void appendUtf8(std::string& out, unsigned cp)
            {
                if (cp < 0x80) out += static_cast<char>(cp);
                else if (cp < 0x800)
                {
                    out += static_cast<char>(0xC0 | (cp >> 6));
                    out += static_cast<char>(0x80 | (cp & 0x3F));
                }
                else if (cp < 0x10000)
                {
                    out += static_cast<char>(0xE0 | (cp >> 12));
                    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                    out += static_cast<char>(0x80 | (cp & 0x3F));
                }
                else
                {
                    out += static_cast<char>(0xF0 | (cp >> 18));
                    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                    out += static_cast<char>(0x80 | (cp & 0x3F));
                }
            }

            bool hex4(unsigned& out)
            {
                if (m_i + 4 > m_s.size())
                    return false;
                out = 0;
                for (int k = 0; k < 4; ++k)
                {
                    char c = m_s[m_i++];
                    out <<= 4;
                    if (c >= '0' && c <= '9') out |= c - '0';
                    else if (c >= 'a' && c <= 'f') out |= c - 'a' + 10;
                    else if (c >= 'A' && c <= 'F') out |= c - 'A' + 10;
                    else return false;
                }
                return true;
            }

            bool parseString(std::string& out)
            {
                if (m_i >= m_s.size() || m_s[m_i] != '"')
                    return false;
                ++m_i;
                while (m_i < m_s.size())
                {
                    char c = m_s[m_i++];
                    if (c == '"')
                        return true;
                    if (c != '\\')
                    {
                        out += c;
                        continue;
                    }
                    if (m_i >= m_s.size())
                        return false;
                    char e = m_s[m_i++];
                    switch (e)
                    {
                        case '"': out += '"'; break;
                        case '\\': out += '\\'; break;
                        case '/': out += '/'; break;
                        case 'b': out += '\b'; break;
                        case 'f': out += '\f'; break;
                        case 'n': out += '\n'; break;
                        case 'r': out += '\r'; break;
                        case 't': out += '\t'; break;
                        case 'u':
                        {
                            unsigned cp;
                            if (!hex4(cp))
                                return false;
                            if (cp >= 0xD800 && cp <= 0xDBFF &&
                                m_s.compare(m_i, 2, "\\u") == 0)
                            {
                                m_i += 2;
                                unsigned lo;
                                if (!hex4(lo))
                                    return false;
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            }
                            appendUtf8(out, cp);
                            break;
                        }
                        default: return false;
                    }
                }
                return false;
            }

            bool parseValue(Value& v, int depth)
            {
                if (depth > 64)
                    return false;
                skipWs();
                if (m_i >= m_s.size())
                    return false;

                char c = m_s[m_i];

                if (c == '{')
                {
                    ++m_i;
                    v.type = Value::Type::Object;
                    skipWs();
                    if (m_i < m_s.size() && m_s[m_i] == '}') { ++m_i; return true; }
                    while (true)
                    {
                        skipWs();
                        std::string key;
                        if (!parseString(key))
                            return false;
                        skipWs();
                        if (m_i >= m_s.size() || m_s[m_i++] != ':')
                            return false;
                        Value child;
                        if (!parseValue(child, depth + 1))
                            return false;
                        v.object[key] = std::move(child);
                        skipWs();
                        if (m_i >= m_s.size())
                            return false;
                        char d = m_s[m_i++];
                        if (d == '}') return true;
                        if (d != ',') return false;
                    }
                }

                if (c == '[')
                {
                    ++m_i;
                    v.type = Value::Type::Array;
                    skipWs();
                    if (m_i < m_s.size() && m_s[m_i] == ']') { ++m_i; return true; }
                    while (true)
                    {
                        Value child;
                        if (!parseValue(child, depth + 1))
                            return false;
                        v.array.push_back(std::move(child));
                        skipWs();
                        if (m_i >= m_s.size())
                            return false;
                        char d = m_s[m_i++];
                        if (d == ']') return true;
                        if (d != ',') return false;
                    }
                }

                if (c == '"')
                {
                    v.type = Value::Type::String;
                    return parseString(v.string);
                }

                if (literal("true")) { v.type = Value::Type::Bool; v.boolean = true; return true; }
                if (literal("false")) { v.type = Value::Type::Bool; v.boolean = false; return true; }
                if (literal("null")) { v.type = Value::Type::Null; return true; }

                char* end = nullptr;
                v.number = std::strtod(m_s.c_str() + m_i, &end);
                size_t consumed = static_cast<size_t>(end - (m_s.c_str() + m_i));
                if (consumed == 0)
                    return false;
                m_i += consumed;
                v.type = Value::Type::Number;
                return true;
            }
        };
    }

    std::optional<Value> parse(const std::string& text)
    {
        return Parser(text).run();
    }

    std::string quote(const std::string& text)
    {
        std::string out = "\"";
        for (unsigned char c : text)
        {
            switch (c)
            {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20)
                    {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    }
                    else
                        out += static_cast<char>(c);
            }
        }
        out += '"';
        return out;
    }
}
