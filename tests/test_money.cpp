#include <doctest/doctest.h>

#include "domain/Money.h"

TEST_CASE("Money parses and formats exact amounts")
{
    CHECK(Money::parse("12")->cents() == 1200);
    CHECK(Money::parse("12.5")->cents() == 1250);
    CHECK(Money::parse("12.50")->cents() == 1250);
    CHECK(Money::parse("0.07")->cents() == 7);
    CHECK(Money::parse("-3.20")->cents() == -320);

    CHECK(Money::fromCents(123450).toString() == "1234.50");
    CHECK(Money::fromCents(7).toString() == "0.07");
    CHECK(Money::fromCents(-320).toString() == "-3.20");
    CHECK(Money().toString() == "0.00");
}

TEST_CASE("Money rejects malformed input")
{
    for (const char* bad : {"", "-", ".", ".5", "1.", "1.234", "1e3", " 5",
                            "5 ", "+5", "abc", "1,5", "99999999999999999999"})
        CHECK_MESSAGE(!Money::parse(bad), "should reject: " << bad);
}

TEST_CASE("Money arithmetic has no rounding drift")
{
    // 0.10 + 0.20 is exactly 0.30 (unlike 0.1 + 0.2 in double).
    CHECK(*Money::parse("0.10") + *Money::parse("0.20") == *Money::parse("0.30"));
    CHECK((*Money::parse("19.99") * 3).toString() == "59.97");
}
