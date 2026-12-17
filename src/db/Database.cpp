#include "Database.h"

#include <cmath>

#include "../core/Util.h"

void Row::set(const std::string& column, const std::string& value, bool isNull) {
    cells_[column] = Cell{value, isNull};
}

bool Row::has(const std::string& column) const { return cells_.count(column) > 0; }

std::vector<std::string> Row::columns() const {
    std::vector<std::string> names;
    for (const auto& c : cells_) names.push_back(c.first);
    return names;
}

bool Row::isNull(const std::string& column) const {
    auto it = cells_.find(column);
    return it == cells_.end() || it->second.null;
}

const std::string& Row::str(const std::string& column) const {
    static const std::string empty;
    auto it = cells_.find(column);
    if (it == cells_.end() || it->second.null) return empty;
    return it->second.value;
}

long long Row::i64(const std::string& column) const {
    // aggregates can come back as "12.0" from some servers, so go through double
    const std::string& s = str(column);
    long long v = util::parseInt(s, 0);
    if (v == 0 && !s.empty()) v = static_cast<long long>(std::llround(util::parseDouble(s, 0)));
    return v;
}

double Row::dbl(const std::string& column) const { return util::parseDouble(str(column), 0.0); }

long long Row::cents(const std::string& column) const { return util::toCents(dbl(column)); }

std::unique_ptr<Row> Database::queryOne(const std::string& sql, const Params& params) {
    auto rows = query(sql, params);
    if (rows.empty()) return nullptr;
    return std::make_unique<Row>(rows.front());
}

long long Database::scalarInt(const std::string& sql, const Params& params) {
    auto rows = query(sql, params);
    if (rows.empty()) return 0;
    return rows.front().i64("v");
}

double Database::scalarDouble(const std::string& sql, const Params& params) {
    auto rows = query(sql, params);
    if (rows.empty()) return 0;
    return rows.front().dbl("v");
}
