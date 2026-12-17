#pragma once

#include <chrono>
#include <string>

#include "application/ServiceErrors.h"
#include "domain/InventoryBatch.h"

namespace batch_validation
{
    inline std::string trim(const std::string& value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    inline bool validDate(const std::string& value)
    {
        if (value.empty())
            return true;
        if (value.size() != 10 || value[4] != '-' || value[7] != '-')
            return false;
        for (size_t i = 0; i < value.size(); ++i)
        {
            if (i != 4 && i != 7 &&
                (value[i] < '0' || value[i] > '9'))
                return false;
        }

        const int year = std::stoi(value.substr(0, 4));
        if (year < 1)
            return false;
        const unsigned month =
            static_cast<unsigned>(std::stoi(value.substr(5, 2)));
        const unsigned day =
            static_cast<unsigned>(std::stoi(value.substr(8, 2)));
        return std::chrono::year_month_day{
                   std::chrono::year{year}, std::chrono::month{month},
                   std::chrono::day{day}}
            .ok();
    }

    inline void normalizeAndValidate(StockBatchDetails& details)
    {
        details.batchNumber = trim(details.batchNumber);
        details.manufacturingDate = trim(details.manufacturingDate);
        details.expirationDate = trim(details.expirationDate);
        details.supplierReference = trim(details.supplierReference);

        if (details.batchNumber.empty())
            throw ValidationError("Batch number is required for batch tracking.");
        if (details.batchNumber.size() > 100)
            throw ValidationError("Batch number must be at most 100 characters.");
        if (details.supplierReference.size() > 100)
            throw ValidationError(
                "Supplier reference must be at most 100 characters.");
        if (!validDate(details.manufacturingDate))
            throw ValidationError(
                "Manufacturing date must be a valid YYYY-MM-DD date.");
        if (!validDate(details.expirationDate))
            throw ValidationError(
                "Expiration date must be a valid YYYY-MM-DD date.");
        if (!details.manufacturingDate.empty() &&
            !details.expirationDate.empty() &&
            details.manufacturingDate > details.expirationDate)
            throw ValidationError(
                "Manufacturing date cannot be after the expiration date.");
    }
}
