// Connectivity check: connects via DatabaseConnection and counts products.
// Needs INVENTORY_DB_USER / INVENTORY_DB_PASSWORD (and optionally
// INVENTORY_DB_HOST, INVENTORY_DB_PORT, INVENTORY_DB_NAME) to be set.

#include <mariadb/conncpp.hpp>

#include <iostream>
#include <memory>

#include "data/DatabaseConnection.h"

int main()
{
    try
    {
        DatabaseConnection db(DatabaseConfig::fromEnvironment());
        db.connect();

        std::cout << "Connected to MariaDB at " << db.describe() << "\n";

        std::unique_ptr<sql::Statement> statement(
            db.get().createStatement());

        std::unique_ptr<sql::ResultSet> result(
            statement->executeQuery("SELECT COUNT(*) FROM products"));

        if (result->next())
            std::cout << "Number of products: " << result->getInt(1) << "\n";

        return 0;
    }
    catch (const DatabaseError& error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Application error: " << error.what() << "\n";
        return 1;
    }
}
