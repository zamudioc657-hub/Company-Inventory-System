#pragma once

#include <algorithm>
#include <string>

// A zero size preserves existing unpaged callers. Only validated numeric
// values are formatted into the SQL limit and offset.
struct ListPage {
    long long page = 1, size = 0, total = 0;

    void setTotal(long long count) {
        total = count;
        if (size) page = std::min(page, 1 + std::max(0LL, total - 1) / size);
    }

    std::string limit() const {
        if (!size) return "";
        return " LIMIT " + std::to_string(size) + " OFFSET " + std::to_string((page - 1) * size);
    }
};
