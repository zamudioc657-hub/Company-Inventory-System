#include "CredentialService.h"

#include <cctype>

#include "../core/Crypto.h"
#include "../core/Errors.h"
#include "../core/Util.h"

namespace {

const int kMaxPinFailures = 5;
const char* const kReminder = "security";

}

void CredentialService::signedIn(long long userId) {
    if (!hasPin(userId))
        notices_.remind(userId, kReminder, "Set a 4-digit PIN to confirm sensitive actions.", "#/settings");
}

void CredentialService::forget(long long userId) { users_.clearSecrets(userId); }

void CredentialService::setPin(long long userId, const std::string& password, const std::string& pin) {
    bool digits = pin.size() == 4;
    for (char c : pin) digits = digits && std::isdigit(static_cast<unsigned char>(c));
    if (!digits) throw badRequest("The PIN must be exactly 4 numbers.");

    auth_.confirmPassword(userId, password);
    users_.setPinHash(userId, crypto::hashPassword(pin));
    notices_.markKindRead(userId, kReminder);
}

bool CredentialService::recordPinFailure(long long userId) {
    if (users_.addPinFailure(userId) < kMaxPinFailures) return false;
    users_.setPinHash(userId, "");
    return true;
}

void CredentialService::confirmPin(long long userId, const std::string& pin) {
    const std::string hash = users_.pinHash(userId);
    if (hash.empty()) throw CredentialError("Set a 4-digit PIN first (Settings > My account).");
    if (pin.empty()) throw CredentialError("Enter your 4-digit PIN to confirm.");

    if (!crypto::verifyPassword(pin, hash)) {
        if (recordPinFailure(userId)) {
            throw IncorrectPin("Too many wrong PINs, so the PIN was removed. Set a new one with your password.");
        }
        throw IncorrectPin("Incorrect PIN.");
    }
    users_.clearPinFailures(userId);
}

