#pragma once

#include <ctime>
#include <map>
#include <string>
#include <vector>

namespace util {

// ---- strings ----
std::string trim(const std::string& s);
std::string toLower(std::string s);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);
std::vector<std::string> split(const std::string& s, char sep);
std::string padLeft(long long n, int width);

// ---- numbers / money (money is kept in cents inside the app) ----
long long toCents(double value);
double fromCents(long long cents);
std::string money(long long cents);
double parseDouble(const std::string& s, double fallback = 0.0);
long long parseInt(const std::string& s, long long fallback = 0);

// ---- dates (all dates are ISO: YYYY-MM-DD, timestamps YYYY-MM-DD HH:MM:SS) ----
std::string nowTimestamp();
std::string today();
bool isValidDate(const std::string& iso);
std::string addDays(const std::string& isoDate, int days);
std::string weekStart(const std::string& isoDate);   // Monday of that week
std::string monthStart(const std::string& isoDate);  // first of the month
std::string addMonths(const std::string& isoDate, int months);
int daysBetween(const std::string& fromIso, const std::string& toIso);

// Used by the demo seeder to back-date records. Not thread safe on purpose,
// it is only ever used before the server starts accepting requests.
class ClockOverride {
public:
    explicit ClockOverride(const std::string& timestamp);
    ~ClockOverride();
};

// ---- http-ish helpers ----
std::string urlDecode(const std::string& s);
std::map<std::string, std::string> parseQuery(const std::string& query);
std::string mimeType(const std::string& path);
std::string base64Decode(const std::string& in);

// ---- csv ----
std::string csvText(const std::string& s);  // quoted, guards against formulas
std::string csvRaw(const std::string& s);   // numbers etc, no formula guard
std::string csvLine(const std::vector<std::string>& cells);

// ---- misc ----
std::string randomHex(size_t bytes);
std::string readFile(const std::string& path, bool* ok = nullptr);
bool writeFile(const std::string& path, const std::string& data);
bool fileExists(const std::string& path);
std::string sanitizeFileName(const std::string& name);

}  // namespace util
