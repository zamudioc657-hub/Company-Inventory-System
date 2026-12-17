#include <stdexcept>
#include "Util.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#endif

namespace util {

namespace {

std::string g_clockOverride;

// Days since 1970-01-01 <-> civil date (public domain algorithm by H. Hinnant)
long long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

void civilFromDays(long long z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + static_cast<int>(era) * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
}

bool parseIso(const std::string& s, int& y, unsigned& m, unsigned& d) {
    if (s.size() < 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    y = std::atoi(s.substr(0, 4).c_str());
    m = static_cast<unsigned>(std::atoi(s.substr(5, 2).c_str()));
    d = static_cast<unsigned>(std::atoi(s.substr(8, 2).c_str()));
    return m >= 1 && m <= 12 && d >= 1 && d <= 31;
}

std::string formatIso(int y, unsigned m, unsigned d) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02u", y, m, d);
    return buf;
}

long long dayNumber(const std::string& iso) {
    int y; unsigned m, d;
    if (!parseIso(iso, y, m, d)) return 0;
    return daysFromCivil(y, m, d);
}

}  // namespace

// ---- strings ----

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool startsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

bool endsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    return out;
}

std::string padLeft(long long n, int width) {
    std::string s = std::to_string(n);
    while (static_cast<int>(s.size()) < width) s.insert(s.begin(), '0');
    return s;
}

// ---- numbers ----

long long toCents(double value) { return std::llround(value * 100.0); }
double fromCents(long long cents) { return static_cast<double>(cents) / 100.0; }

std::string money(long long cents) {
    bool neg = cents < 0;
    long long a = neg ? -cents : cents;
    char buf[48];
    std::snprintf(buf, sizeof buf, "%s%lld.%02lld", neg ? "-" : "", a / 100, a % 100);
    return buf;
}

double parseDouble(const std::string& s, double fallback) {
    std::string t = trim(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || *end != '\0') return fallback;
    return v;
}

long long parseInt(const std::string& s, long long fallback) {
    std::string t = trim(s);
    if (t.empty()) return fallback;
    char* end = nullptr;
    long long v = std::strtoll(t.c_str(), &end, 10);
    if (end == t.c_str() || *end != '\0') return fallback;
    return v;
}

// ---- dates ----

std::string nowTimestamp() {
    if (!g_clockOverride.empty()) return g_clockOverride;
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[24];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tmv);
    return buf;
}

std::string today() { return nowTimestamp().substr(0, 10); }

bool isValidDate(const std::string& iso) {
    int y; unsigned m, d;
    if (iso.size() != 10 || !parseIso(iso, y, m, d)) return false;
    int y2; unsigned m2, d2;
    civilFromDays(daysFromCivil(y, m, d), y2, m2, d2);
    return y2 == y && m2 == m && d2 == d;
}

std::string addDays(const std::string& iso, int days) {
    int y; unsigned m, d;
    if (!parseIso(iso, y, m, d)) return iso;
    civilFromDays(daysFromCivil(y, m, d) + days, y, m, d);
    return formatIso(y, m, d);
}

std::string weekStart(const std::string& iso) {
    long long n = dayNumber(iso);
    int weekday = static_cast<int>(((n + 4) % 7 + 7) % 7);  // 0 = Sunday
    int back = (weekday + 6) % 7;                           // days since Monday
    return addDays(iso, -back);
}

std::string monthStart(const std::string& iso) {
    int y; unsigned m, d;
    if (!parseIso(iso, y, m, d)) return iso;
    return formatIso(y, m, 1);
}

std::string addMonths(const std::string& iso, int months) {
    int y; unsigned m, d;
    if (!parseIso(iso, y, m, d)) return iso;
    int total = y * 12 + static_cast<int>(m) - 1 + months;
    return formatIso(total / 12, static_cast<unsigned>(total % 12) + 1, 1);
}

int daysBetween(const std::string& a, const std::string& b) {
    return static_cast<int>(dayNumber(b) - dayNumber(a));
}

ClockOverride::ClockOverride(const std::string& ts) { g_clockOverride = ts; }
ClockOverride::~ClockOverride() { g_clockOverride.clear(); }

// ---- http helpers ----

std::string urlDecode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') out += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                 std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else out += s[i];
    }
    return out;
}

std::map<std::string, std::string> parseQuery(const std::string& query) {
    std::map<std::string, std::string> out;
    for (const auto& part : split(query, '&')) {
        if (part.empty()) continue;
        size_t eq = part.find('=');
        if (eq == std::string::npos) out[urlDecode(part)] = "";
        else out[urlDecode(part.substr(0, eq))] = urlDecode(part.substr(eq + 1));
    }
    return out;
}

std::string mimeType(const std::string& path) {
    std::string p = toLower(path);
    if (endsWith(p, ".html")) return "text/html; charset=utf-8";
    if (endsWith(p, ".css")) return "text/css; charset=utf-8";
    if (endsWith(p, ".js")) return "application/javascript; charset=utf-8";
    if (endsWith(p, ".json")) return "application/json; charset=utf-8";
    if (endsWith(p, ".svg")) return "image/svg+xml";
    if (endsWith(p, ".png")) return "image/png";
    if (endsWith(p, ".jpg") || endsWith(p, ".jpeg")) return "image/jpeg";
    if (endsWith(p, ".gif")) return "image/gif";
    if (endsWith(p, ".webp")) return "image/webp";
    if (endsWith(p, ".ico")) return "image/x-icon";
    if (endsWith(p, ".txt")) return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

std::string base64Decode(const std::string& in) {
    static const std::string chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, bits = -8;
    for (unsigned char c : in) {
        if (c == '=' || std::isspace(c)) continue;
        size_t pos = chars.find(static_cast<char>(c));
        if (pos == std::string::npos) return "";
        val = (val << 6) + static_cast<int>(pos);
        bits += 6;
        if (bits >= 0) {
            out += static_cast<char>((val >> bits) & 0xFF);
            bits -= 8;
        }
    }
    return out;
}

// ---- csv ----

std::string csvRaw(const std::string& s) {
    if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    return out + "\"";
}

std::string csvText(const std::string& s) {
    // Spreadsheet apps run cells that start with these characters as formulas.
    if (!s.empty() && (s[0] == '=' || s[0] == '+' || s[0] == '-' || s[0] == '@' || s[0] == '\t'))
        return csvRaw("'" + s);
    return csvRaw(s);
}

std::string csvLine(const std::vector<std::string>& cells) {
    std::string out;
    for (size_t i = 0; i < cells.size(); ++i) {
        if (i) out += ',';
        out += cells[i];
    }
    return out + "\r\n";
}

// ---- misc ----

std::string randomHex(size_t bytes) {
    std::vector<unsigned char> buf(bytes);
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) throw std::runtime_error("Random source unavailable");
#else
    std::ifstream rnd("/dev/urandom", std::ios::binary);
    if (!rnd.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(bytes))) throw std::runtime_error("Random source unavailable");
#endif
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char b : buf) {
        out += hex[b >> 4];
        out += hex[b & 15];
    }
    return out;
}

std::string readFile(const std::string& path, bool* ok) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f) {
        if (ok) *ok = false;
        return "";
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    if (ok) *ok = true;
    return ss.str();
}

bool writeFile(const std::string& path, const std::string& data) {
    std::filesystem::path p = std::filesystem::u8path(path);
    std::error_code ec;
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(f);
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(std::filesystem::u8path(path), ec);
}

std::string sanitizeFileName(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_') out += c;
        else out += '_';
    }
    if (out.empty() || out[0] == '.') out = "file" + out;
    return out;
}

}  // namespace util
