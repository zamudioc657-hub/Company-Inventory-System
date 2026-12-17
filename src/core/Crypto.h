#pragma once

#include <string>

namespace crypto {

std::string sha256(const std::string& data);  // raw 32 bytes
std::string hmacSha256(const std::string& key, const std::string& data);
std::string toHex(const std::string& raw);
std::string fromHex(const std::string& hex);

// Passwords are stored as  pbkdf2_sha256$<iterations>$<salt hex>$<hash hex>
std::string hashPassword(const std::string& password);
bool verifyPassword(const std::string& password, const std::string& stored);

// PBKDF2 with an explicit salt and iteration count (exposed for testing)
std::string pbkdf2Sha256(const std::string& password, const std::string& salt, unsigned iterations, size_t keyLen);

bool constantTimeEquals(const std::string& a, const std::string& b);

// Reversible, tamper-checked encryption for a short secret that must be shown again. `context` ties the result
// to its owner, so a sealed value copied to another record does not open. openSecret returns false on any mismatch.
std::string sealSecret(const std::string& key, const std::string& context, const std::string& plain);
bool openSecret(const std::string& key, const std::string& context, const std::string& sealed, std::string& plain);

}  // namespace crypto
