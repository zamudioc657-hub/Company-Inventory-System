#include "AuthService.h"

#include "../core/Crypto.h"
#include "../core/Errors.h"
#include "../core/Util.h"

namespace {

const int kMaxFailures = 5;
const int kLockSeconds = 60;

AuthUser makeAuthUser(const User& u, const std::vector<std::string>& perms) {
    AuthUser a;
    a.id = u.id;
    a.username = u.username;
    a.fullName = u.fullName;
    a.photo = u.photo;
    a.roleCode = u.roleCode;
    a.roleName = u.roleName;
    a.roleId = u.roleId;
    for (const auto& code : perms) {
        if (AuthUser::allowedForRole(a.roleCode, code)) a.permissions.insert(code);
    }
    return a;
}

}  // namespace

namespace {

// Unlocks for its lifetime and always locks again, even if something throws.
struct Unlocked {
    std::mutex* m;
    explicit Unlocked(std::mutex* mutex) : m(mutex) { if (m) m->unlock(); }
    ~Unlocked() { if (m) m->lock(); }
};

}  // namespace

AuthUser AuthService::login(const std::string& usernameIn, const std::string& password, std::mutex* heldLock) {
    std::string username = util::toLower(util::trim(usernameIn));
    if (username.empty() || password.empty()) throw badRequest("Enter your username and password.");

    if (username.size() > 128 || password.size() > 128) throw unauthorized("Incorrect username or password.");
    Attempts& att = attempts_[username];
    std::time_t now = std::time(nullptr);
    if (att.lockedUntil > now)
        throw forbidden("Too many failed attempts. Please wait a minute and try again.");

    auto user = users_.findByUsername(username);
    // Verify against a dummy hash when the user does not exist so timing stays similar.
    static const std::string dummy = crypto::hashPassword("not-a-real-password");
    bool ok = false;
    {
        Unlocked free(heldLock);
        ok = crypto::verifyPassword(password, user ? user->passwordHash : dummy) && user.has_value();
    }

    // A reset or disable may have completed while hashing outside the DB lock.
    if (ok) {
        auto current = users_.findById(user->id);
        ok = current && current->passwordHash == user->passwordHash && current->username == user->username;
        if (ok) user = current;
    }
    if (att.lockedUntil > std::time(nullptr)) throw forbidden("Please try again later.");
    if (!ok || user->status != "active") {
        if (++att.failures >= kMaxFailures) {
            att.lockedUntil = now + kLockSeconds;
            att.failures = 0;
        }

        throw unauthorized("Incorrect username or password.");
    }

    att = Attempts{};
    if (util::parseInt(util::split(user->passwordHash, '$')[1], 0) < 600000)
        users_.setPassword(user->id, crypto::hashPassword(password));
    users_.touchLogin(user->id, util::nowTimestamp());
    return makeAuthUser(*user, users_.permissionsForRole(user->roleId));
}

// Used before a delete: the person at the keyboard must know the password of the signed-in account.
// Shares the lock-out idea of the login (5 mistakes, one minute) so it cannot be used to guess the password.
void AuthService::confirmPassword(long long userId, const std::string& password) {
    Attempts& att = attempts_["confirm:" + std::to_string(userId)];
    std::time_t now = std::time(nullptr);
    if (att.lockedUntil > now) throw CredentialError("Too many wrong passwords. Please wait a minute and try again.");
    if (password.empty()) throw CredentialError("Enter your password to confirm.");

    auto user = users_.findById(userId);
    if (!user || user->status != "active" || !crypto::verifyPassword(password, user->passwordHash)) {
        if (++att.failures >= kMaxFailures) {
            att.lockedUntil = now + kLockSeconds;
            att.failures = 0;
        }
        throw CredentialError("Incorrect password.");
    }
    att = Attempts{};
}

AuthUser AuthService::approver(const std::string& usernameIn, const std::string& password) {
    std::string username = util::toLower(util::trim(usernameIn));
    if (username.empty() || password.empty()) throw CredentialError("Enter the username and password of an admin or super admin.");
    Attempts& att = attempts_["approve:" + username];
    std::time_t now = std::time(nullptr);
    if (att.lockedUntil > now) throw CredentialError("Too many wrong attempts. Please wait a minute and try again.");

    auto user = users_.findByUsername(username);
    bool ok = user && user->status == "active" && crypto::verifyPassword(password, user->passwordHash) &&
              (user->roleCode == "admin" || user->roleCode == "super_admin");
    if (!ok) {
        if (++att.failures >= kMaxFailures) {
            att.lockedUntil = now + kLockSeconds;
            att.failures = 0;
        }
        // the same words for a wrong password, an unknown name and a non-admin, so nothing is revealed
        throw CredentialError("Those are not the credentials of an admin or super admin.");
    }
    att = Attempts{};
    return makeAuthUser(*user, users_.permissionsForRole(user->roleId));
}

std::optional<AuthUser> AuthService::load(long long userId) {
    auto user = users_.findById(userId);
    if (!user || user->status != "active") return std::nullopt;
    return makeAuthUser(*user, users_.permissionsForRole(user->roleId));
}
