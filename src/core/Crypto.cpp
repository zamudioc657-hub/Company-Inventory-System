#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#endif
#include <stdexcept>
#include "Crypto.h"

#include <cstdint>
#include <cstring>
#include <vector>

#include "Util.h"

namespace crypto {

namespace {

const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

struct Sha256Ctx {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char buf[64];
    size_t bufLen = 0;
    uint64_t total = 0;

    void block(const unsigned char* p) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) | (uint32_t(p[i * 4 + 2]) << 8) |
                   uint32_t(p[i * 4 + 3]);
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    void update(const unsigned char* data, size_t len) {
        total += len;
        while (len > 0) {
            size_t take = 64 - bufLen;
            if (take > len) take = len;
            std::memcpy(buf + bufLen, data, take);
            bufLen += take; data += take; len -= take;
            if (bufLen == 64) { block(buf); bufLen = 0; }
        }
    }

    std::string finish() {
        uint64_t bits = total * 8;
        unsigned char pad = 0x80;
        update(&pad, 1);
        unsigned char zero = 0;
        while (bufLen != 56) update(&zero, 1);
        unsigned char lenBytes[8];
        for (int i = 0; i < 8; ++i) lenBytes[i] = static_cast<unsigned char>(bits >> (56 - 8 * i));
        update(lenBytes, 8);
        std::string out(32, '\0');
        for (int i = 0; i < 8; ++i) {
            out[i * 4] = static_cast<char>(h[i] >> 24);
            out[i * 4 + 1] = static_cast<char>(h[i] >> 16);
            out[i * 4 + 2] = static_cast<char>(h[i] >> 8);
            out[i * 4 + 3] = static_cast<char>(h[i]);
        }
        return out;
    }
};

const unsigned kIterations = 600000;

}  // namespace

std::string sha256(const std::string& data) {
    Sha256Ctx c;
    c.update(reinterpret_cast<const unsigned char*>(data.data()), data.size());
    return c.finish();
}

std::string hmacSha256(const std::string& keyIn, const std::string& data) {
    std::string key = keyIn;
    if (key.size() > 64) key = sha256(key);
    key.resize(64, '\0');
    std::string ipad(64, 0), opad(64, 0);
    for (int i = 0; i < 64; ++i) {
        ipad[i] = static_cast<char>(key[i] ^ 0x36);
        opad[i] = static_cast<char>(key[i] ^ 0x5c);
    }
    return sha256(opad + sha256(ipad + data));
}

std::string toHex(const std::string& raw) {
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : raw) {
        out += hex[c >> 4];
        out += hex[c & 15];
    }
    return out;
}

std::string fromHex(const std::string& hex) {
    std::string out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2)
        out += static_cast<char>(std::strtol(hex.substr(i, 2).c_str(), nullptr, 16));
    return out;
}

std::string pbkdf2Sha256(const std::string& password, const std::string& salt, unsigned iterations, size_t keyLen) {
#ifdef _WIN32
    std::string derived(keyLen, 0);
    BCRYPT_ALG_HANDLE provider = nullptr;
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG))
        throw std::runtime_error("Cannot open SHA-256 provider");
    auto status = BCryptDeriveKeyPBKDF2(provider,
        reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())), password.size(),
        reinterpret_cast<PUCHAR>(const_cast<char*>(salt.data())), salt.size(), iterations,
        reinterpret_cast<PUCHAR>(derived.data()), derived.size(), 0);
    BCryptCloseAlgorithmProvider(provider, 0);
    if (status) throw std::runtime_error("Password derivation failed");
    return derived;
#else
    std::string out;
    for (uint32_t block = 1; out.size() < keyLen; ++block) {
        std::string idx(4, '\0');
        idx[0] = static_cast<char>(block >> 24);
        idx[1] = static_cast<char>(block >> 16);
        idx[2] = static_cast<char>(block >> 8);
        idx[3] = static_cast<char>(block);
        std::string u = hmacSha256(password, salt + idx);
        std::string t = u;
        for (unsigned i = 1; i < iterations; ++i) {
            u = hmacSha256(password, u);
            for (size_t j = 0; j < t.size(); ++j) t[j] = static_cast<char>(t[j] ^ u[j]);
        }
        out += t;
    }
    out.resize(keyLen);
    return out;
#endif
}

bool constantTimeEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

std::string hashPassword(const std::string& password) {
    std::string salt = fromHex(util::randomHex(16));
    std::string hash = pbkdf2Sha256(password, salt, kIterations, 32);
    return "pbkdf2_sha256$" + std::to_string(kIterations) + "$" + toHex(salt) + "$" + toHex(hash);
}

bool verifyPassword(const std::string& password, const std::string& stored) {
    auto parts = util::split(stored, '$');
    if (parts.size() != 4 || parts[0] != "pbkdf2_sha256") return false;
    unsigned iterations = static_cast<unsigned>(util::parseInt(parts[1], 0));
    if (iterations < 1000 || iterations > 5000000) return false;
    if (parts[2].size() != 32 || parts[3].size() != 64 ||
        (parts[2] + parts[3]).find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    std::string salt = fromHex(parts[2]);
    std::string expected = fromHex(parts[3]);
    if (salt.size() != 16 || expected.size() != 32) return false;
    return constantTimeEquals(pbkdf2Sha256(password, salt, iterations, expected.size()), expected);
}

namespace {

// HMAC-SHA256 in counter mode as the key stream; applying it twice gives the input back.
std::string applyStream(const std::string& key, const std::string& nonce, const std::string& data) {
    const std::string streamKey = hmacSha256(key, "stream");
    std::string out = data, block;
    for (size_t i = 0; i < data.size(); ++i) {
        if (i % 32 == 0) block = hmacSha256(streamKey, nonce + std::to_string(i / 32));
        out[i] = static_cast<char>(data[i] ^ block[i % 32]);
    }
    return out;
}

std::string secretTag(const std::string& key, const std::string& context, const std::string& nonce, const std::string& cipher) {
    return hmacSha256(hmacSha256(key, "tag"), std::to_string(context.size()) + ":" + context + nonce + cipher);
}

}  // namespace

std::string sealSecret(const std::string& key, const std::string& context, const std::string& plain) {
    std::string nonce = fromHex(util::randomHex(16));
    std::string cipher = applyStream(key, nonce, plain);
    return "v1$" + toHex(nonce) + "$" + toHex(cipher) + "$" + toHex(secretTag(key, context, nonce, cipher));
}

bool openSecret(const std::string& key, const std::string& context, const std::string& sealed, std::string& plain) {
    auto parts = util::split(sealed, '$');
    if (parts.size() != 4 || parts[0] != "v1") return false;
    std::string nonce = fromHex(parts[1]), cipher = fromHex(parts[2]);
    if (!constantTimeEquals(secretTag(key, context, nonce, cipher), fromHex(parts[3]))) return false;
    plain = applyStream(key, nonce, cipher);
    return true;
}

}  // namespace crypto
