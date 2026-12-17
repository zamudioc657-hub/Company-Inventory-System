#pragma once

#include <string>

#include "../repositories/ProductRepository.h"
#include "../repositories/ReportRepository.h"
#include "../repositories/SaleRepository.h"

struct CsvFile {
    std::string filename;
    std::string content;  // UTF-8 with BOM so Excel opens accents correctly
};

class ExportService {
public:
    ExportService(ProductRepository& products, SaleRepository& sales) : products_(products), sales_(sales) {}

    CsvFile inventory();                                             // product list
    CsvFile inventoryReport();                                       // with stock values
    CsvFile salesRecords(const std::string& from, const std::string& to);  // one row per product sold
    CsvFile transactions(const std::string& from, const std::string& to);  // one row per transaction

private:
    ProductRepository& products_;
    SaleRepository& sales_;
};
