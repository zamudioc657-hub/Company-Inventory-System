#pragma once

#include "../db/Database.h"

// Fills an empty database (SQLite demo file or a fresh MySQL schema) with fictional
// demonstration data: users, categories, suppliers, products and about ten weeks
// of sales. Sales go through the real SalesService so stock and totals stay consistent.
namespace demo {

bool databaseIsEmpty(Database& db);
void seed(Database& db);

}  // namespace demo
