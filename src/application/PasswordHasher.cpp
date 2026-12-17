#include "application/PasswordHasher.h"

#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <limits>
#include <stdexcept>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace
{
    constexpr ULONG kIterations = 600000;
    constexpr ULONG kSaltBytes = 16;
    constexpr ULONG kHashBytes = 32;
    constexpr char kHex[] = "0123456789abcdef";

    void checkStatus(NTSTATUS status, const char* operation)
    {
        if (status < 0)
            throw std::runtime_error(std::string(operation) +
                                     " failed (NTSTATUS " +
                                     std::to_string(status) + ").");
    }

    std::string hexEncode(const unsigned char* bytes, size_t size)
    {
        std::string result;
        result.reserve(size * 2);
        for (size_t i = 0; i < size; ++i)
        {
            result.push_back(kHex[bytes[i] >> 4]);
            result.push_back(kHex[bytes[i] & 0x0f]);
        }
        return result;
    }

    int hexValue(char value)
    {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        return -1;
    }

    bool hexDecode(const std::string& encoded,
                   unsigned char* output, size_t expectedSize)
    {
        if (encoded.size() != expectedSize * 2)
            return false;
        for (size_t i = 0; i < expectedSize; ++i)
        {
            const int high = hexValue(encoded[i * 2]);
            const int low = hexValue(encoded[i * 2 + 1]);
            if (high < 0 || low < 0)
                return false;
            output[i] = static_cast<unsigned char>((high << 4) | low);
        }
        return true;
    }

    std::array<unsigned char, kHashBytes> derive(
        const std::string& password,
        const std::array<unsigned char, kSaltBytes>& salt)
    {
        if (password.size() > (std::numeric_limits<ULONG>::max)())
            throw std::runtime_error("Password is too long to hash.");

        BCRYPT_ALG_HANDLE algorithm = nullptr;
        checkStatus(BCryptOpenAlgorithmProvider(
                        &algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                        BCRYPT_ALG_HANDLE_HMAC_FLAG),
                    "Opening the password hashing algorithm");

        std::array<unsigned char, kHashBytes> output{};
        const NTSTATUS status = BCryptDeriveKeyPBKDF2(
            algorithm,
            reinterpret_cast<PUCHAR>(
                const_cast<char*>(password.data())),
            static_cast<ULONG>(password.size()),
            const_cast<PUCHAR>(salt.data()),
            static_cast<ULONG>(salt.size()),
            kIterations,
            output.data(),
            static_cast<ULONG>(output.size()),
            0);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        checkStatus(status, "Deriving the password hash");
        return output;
    }

    bool constantTimeEqual(const unsigned char* left,
                           const unsigned char* right, size_t size)
    {
        unsigned char difference = 0;
        for (size_t i = 0; i < size; ++i)
            difference |= left[i] ^ right[i];
        return difference == 0;
    }
}

std::string PasswordHasher::hashPassword(const std::string& password) const
{
    std::array<unsigned char, kSaltBytes> salt{};
    checkStatus(BCryptGenRandom(
                    nullptr, salt.data(), static_cast<ULONG>(salt.size()),
                    BCRYPT_USE_SYSTEM_PREFERRED_RNG),
                "Generating a password salt");
    auto digest = derive(password, salt);
    const std::string encoded =
        "pbkdf2-sha256$" + std::to_string(kIterations) + "$" +
        hexEncode(salt.data(), salt.size()) + "$" +
        hexEncode(digest.data(), digest.size());
    SecureZeroMemory(digest.data(), digest.size());
    return encoded;
}

bool PasswordHasher::verifyPassword(
    const std::string& password, const std::string& encodedHash) const
{
    constexpr const char* prefix = "pbkdf2-sha256$600000$";
    if (encodedHash.rfind(prefix, 0) != 0)
        return false;
    const size_t saltStart = std::char_traits<char>::length(prefix);
    const size_t separator = encodedHash.find('$', saltStart);
    if (separator == std::string::npos ||
        encodedHash.find('$', separator + 1) != std::string::npos)
        return false;

    std::array<unsigned char, kSaltBytes> salt{};
    std::array<unsigned char, kHashBytes> expected{};
    if (!hexDecode(encodedHash.substr(saltStart, separator - saltStart),
                   salt.data(), salt.size()) ||
        !hexDecode(encodedHash.substr(separator + 1),
                   expected.data(), expected.size()))
        return false;

    auto actual = derive(password, salt);
    const bool matches =
        constantTimeEqual(actual.data(), expected.data(), actual.size());
    SecureZeroMemory(actual.data(), actual.size());
    return matches;
}

std::string PasswordHasher::generateToken() const
{
    std::array<unsigned char, 32> bytes{};
    checkStatus(BCryptGenRandom(
                    nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                    BCRYPT_USE_SYSTEM_PREFERRED_RNG),
                "Generating a session token");
    return hexEncode(bytes.data(), bytes.size());
}
