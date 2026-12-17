#include <doctest/doctest.h>

#include <cstdlib>
#include <string>

#include "data/DatabaseConnection.h"

namespace
{
    void setEnv(const char* name, const char* value)
    {
        _putenv_s(name, value); // empty value removes the variable on Windows
    }

    void clearAll()
    {
        for (const char* n : {"INVENTORY_DB_HOST", "INVENTORY_DB_PORT",
                              "INVENTORY_DB_NAME", "INVENTORY_DB_USER",
                              "INVENTORY_DB_PASSWORD"})
            setEnv(n, "");
    }
}

TEST_CASE("DatabaseConfig requires credentials")
{
    clearAll();
    CHECK_THROWS_AS(DatabaseConfig::fromEnvironment(), DatabaseError);

    setEnv("INVENTORY_DB_USER", "u");
    CHECK_THROWS_AS(DatabaseConfig::fromEnvironment(), DatabaseError);
    clearAll();
}

TEST_CASE("DatabaseConfig applies defaults and overrides")
{
    clearAll();
    setEnv("INVENTORY_DB_USER", "u");
    setEnv("INVENTORY_DB_PASSWORD", "p");

    auto c = DatabaseConfig::fromEnvironment();
    CHECK(c.host == "127.0.0.1");
    CHECK(c.port == 3306);
    CHECK(c.database == "inventory_db");

    setEnv("INVENTORY_DB_HOST", "db.internal");
    setEnv("INVENTORY_DB_PORT", "3307");
    setEnv("INVENTORY_DB_NAME", "other");
    c = DatabaseConfig::fromEnvironment();
    CHECK(c.host == "db.internal");
    CHECK(c.port == 3307);
    CHECK(c.database == "other");
    clearAll();
}

TEST_CASE("DatabaseConfig rejects an invalid port")
{
    clearAll();
    setEnv("INVENTORY_DB_USER", "u");
    setEnv("INVENTORY_DB_PASSWORD", "p");
    for (const char* bad : {"abc", "0", "70000", "33a06"})
    {
        setEnv("INVENTORY_DB_PORT", bad);
        CHECK_THROWS_AS(DatabaseConfig::fromEnvironment(), DatabaseError);
    }
    clearAll();
}

TEST_CASE("DatabaseConnection reports failures without leaking the password")
{
    DatabaseConfig c;
    c.host = "127.0.0.1";
    c.port = 1; // nothing listens here
    c.user = "u";
    c.password = "s3cret-password";

    DatabaseConnection db(c);
    CHECK_FALSE(db.isConnected());
    try
    {
        db.connect();
        FAIL("expected connect() to throw");
    }
    catch (const DatabaseError& e)
    {
        CHECK(std::string(e.what()).find("s3cret-password") ==
              std::string::npos);
    }
    CHECK_FALSE(db.isConnected());
}
