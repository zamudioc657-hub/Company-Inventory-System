#include <doctest/doctest.h>

#include <string>

#include "desktop/Json.h"

// Tests marked doctest::should_fail() document KNOWN LIMITATIONS of the
// current parser: they assert the *correct* (strict RFC 8259) behaviour, which
// the parser does not yet have. When the parser is fixed these tests start
// "passing unexpectedly" and doctest reports that as a failure - at that
// point delete the should_fail decorator.

namespace
{
    bool accepts(const std::string& text) { return json::parse(text).has_value(); }
}

// ---------------------------------------------------------------------------
// Basic behaviour (must keep working)
// ---------------------------------------------------------------------------

TEST_CASE("parses scalars, arrays and objects")
{
    auto v = json::parse(R"({"a":1,"b":[true,false,null],"c":"x","d":-2.5e2})");
    REQUIRE(v);
    CHECK(v->find("a")->number == 1);
    CHECK(v->find("b")->array.size() == 3);
    CHECK(v->find("b")->array[0].boolean == true);
    CHECK(v->find("b")->array[2].type == json::Value::Type::Null);
    CHECK(v->getString("c") == "x");
    CHECK(v->find("d")->number == doctest::Approx(-250.0));
}

TEST_CASE("rejects structurally malformed input")
{
    CHECK_FALSE(accepts(""));
    CHECK_FALSE(accepts("{"));
    CHECK_FALSE(accepts("[1,2"));
    CHECK_FALSE(accepts(R"({"a" 1})"));
    CHECK_FALSE(accepts(R"({"a":1,})") );
    CHECK_FALSE(accepts(R"({a:1})"));
    CHECK_FALSE(accepts("[1] x"));
    CHECK_FALSE(accepts(R"("unterminated)"));
    CHECK_FALSE(accepts("tru"));
}

TEST_CASE("rejects excessive nesting")
{
    std::string deep(200, '[');
    deep += std::string(200, ']');
    CHECK_FALSE(accepts(deep));
}

TEST_CASE("quote escapes special characters")
{
    CHECK(json::quote("a\"b\\c\n") == R"("a\"b\\c\n")");
    CHECK(json::quote(std::string("\x01", 1)) == "\"\\u0001\"");
    auto round = json::parse(json::quote("line1\nline2\t\"q\""));
    REQUIRE(round);
    CHECK(round->string == "line1\nline2\t\"q\"");
}

// ---------------------------------------------------------------------------
// Escapes and Unicode
// ---------------------------------------------------------------------------

TEST_CASE("decodes simple escapes and BMP unicode")
{
    auto v = json::parse(R"("a\n\t\"\\\/\u00e9")");
    REQUIRE(v);
    CHECK(v->string == "a\n\t\"\\/\xC3\xA9");
}

TEST_CASE("decodes a valid surrogate pair")
{
    auto v = json::parse(R"("\ud83d\ude00")"); // U+1F600
    REQUIRE(v);
    CHECK(v->string == "\xF0\x9F\x98\x80");
}

TEST_CASE("rejects invalid escape sequences")
{
    CHECK_FALSE(accepts(R"("\x")"));
    CHECK_FALSE(accepts(R"("\q")"));
    CHECK_FALSE(accepts(R"("\u12G4")"));
    CHECK_FALSE(accepts(R"("\u12")"));
    CHECK_FALSE(accepts(R"("\)"));
}

TEST_CASE("LIMITATION: lone high surrogate is accepted"
          * doctest::should_fail())
{
    CHECK_FALSE(accepts(R"("\ud83d")"));
    CHECK_FALSE(accepts(R"("\ud83dabc")"));
}

TEST_CASE("LIMITATION: lone low surrogate is accepted"
          * doctest::should_fail())
{
    CHECK_FALSE(accepts(R"("\ude00")"));
}

TEST_CASE("LIMITATION: high surrogate followed by a non-low-surrogate escape"
          * doctest::should_fail())
{
    // \ud83d\u0041 is invalid; the parser computes a garbage code point.
    CHECK_FALSE(accepts(R"("\ud83d\u0041")"));
}

TEST_CASE("LIMITATION: raw control characters inside strings are accepted"
          * doctest::should_fail())
{
    CHECK_FALSE(accepts(std::string("\"a\nb\"")));
    CHECK_FALSE(accepts(std::string("\"a\tb\"")));
}

// ---------------------------------------------------------------------------
// Numbers: strtod() accepts formats outside the JSON grammar
// ---------------------------------------------------------------------------

TEST_CASE("accepts valid JSON numbers")
{
    CHECK(accepts("0"));
    CHECK(accepts("-0"));
    CHECK(accepts("12"));
    CHECK(accepts("-12.5"));
    CHECK(accepts("1e5"));
    CHECK(accepts("1E+5"));
    CHECK(accepts("1.5e-3"));
}

TEST_CASE("LIMITATION: leading '+' is accepted" * doctest::should_fail())
{
    CHECK_FALSE(accepts("+1"));
}

TEST_CASE("LIMITATION: leading zeros are accepted" * doctest::should_fail())
{
    CHECK_FALSE(accepts("01"));
    CHECK_FALSE(accepts("-007"));
}

TEST_CASE("LIMITATION: hexadecimal numbers are accepted"
          * doctest::should_fail())
{
    CHECK_FALSE(accepts("0x10"));
}

TEST_CASE("LIMITATION: Infinity and NaN are accepted" * doctest::should_fail())
{
    CHECK_FALSE(accepts("Infinity"));
    CHECK_FALSE(accepts("-inf"));
    CHECK_FALSE(accepts("nan"));
}

TEST_CASE("LIMITATION: numbers without integer or fraction digits are accepted"
          * doctest::should_fail())
{
    CHECK_FALSE(accepts(".5"));
    CHECK_FALSE(accepts("1."));
    CHECK_FALSE(accepts("-.5"));
}

TEST_CASE("LIMITATION: out-of-range numbers overflow to infinity silently"
          * doctest::should_fail())
{
    CHECK_FALSE(accepts("1e999"));
}

TEST_CASE("LIMITATION: whitespace-prefixed number tokens via strtod"
          * doctest::should_fail())
{
    // After a ':' the parser skips whitespace itself, so this is valid; but
    // strtod would also skip other whitespace such as \f or \v, which JSON
    // does not allow.
    CHECK_FALSE(accepts(std::string("{\"a\":\f1}")));
    CHECK_FALSE(accepts(std::string("{\"a\":\v1}")));
}
