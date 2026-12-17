#pragma once

#include <string>

#include "../core/Json.h"
#include "../repositories/ProductRepository.h"
#include "../repositories/ReportRepository.h"
#include "AuthService.h"

class ReportService {
public:
    ReportService(ReportRepository& reports, ProductRepository& products) : reports_(reports), products_(products) {}

    // Fills in defaults (last 30 days) and validates the range. Throws AppError(400).
    static void normalizePeriod(std::string& from, std::string& to);

    Json dashboard(const AuthUser& actor, std::string from, std::string to);
    // group: day | week | month
    Json salesReport(std::string from, std::string to, const std::string& group);
    Json inventoryReport();

private:
    Json series(const std::vector<DailyTotal>& daily, const std::string& from, const std::string& to,
                const std::string& group);

    ReportRepository& reports_;
    ProductRepository& products_;
};
