#include <doctest/doctest.h>

#include "application/PasswordHasher.h"

TEST_CASE("PasswordHasher stores salted PBKDF2 hashes and verifies them")
{
    PasswordHasher hasher;
    const std::string first =
        hasher.hashPassword("correct horse battery staple");
    const std::string second =
        hasher.hashPassword("correct horse battery staple");

    CHECK(first.rfind("pbkdf2-sha256$600000$", 0) == 0);
    CHECK(first != second);
    CHECK(hasher.verifyPassword("correct horse battery staple", first));
    CHECK_FALSE(hasher.verifyPassword("incorrect password", first));
    CHECK_FALSE(hasher.verifyPassword("correct horse battery staple",
                                      "not-a-supported-hash"));
    CHECK(hasher.generateToken() != hasher.generateToken());
}
