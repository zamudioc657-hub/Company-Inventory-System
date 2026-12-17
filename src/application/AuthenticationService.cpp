#include "application/AuthenticationService.h"

#include <algorithm>
#include <cctype>
#include "application/ServiceErrors.h"

namespace
{
    constexpr auto kIdleTimeout = std::chrono::minutes(30);
    constexpr auto kMaximumLifetime = std::chrono::hours(8);
    constexpr auto kLockoutDuration = std::chrono::minutes(15);
    constexpr int kMaxFailedAttempts = 5;

    std::string trim(const std::string& value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    std::string normalizeUsername(std::string username)
    {
        std::transform(username.begin(), username.end(), username.begin(),
                       [](unsigned char ch)
                       { return static_cast<char>(std::tolower(ch)); });
        return username;
    }
}

AuthenticationService::AuthenticationService(
    IUserRepository& repository, const IPasswordHasher& passwordHasher)
    : m_repository(repository), m_passwordHasher(passwordHasher),
      m_dummyHash(passwordHasher.hashPassword(
          "dummy-password-used-only-to-equalize-login-work"))
{
}

LoginResult AuthenticationService::login(
    const std::string& rawUsername, const std::string& password)
{
    const std::string username = trim(rawUsername);
    const std::string key = normalizeUsername(username);
    if (username.empty() || username.size() > 100)
        throw ValidationError("Invalid username or password.");

    const auto now = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto it = m_loginFailures.begin(); it != m_loginFailures.end();)
        {
            if (now - it->second.lastAttempt >= kLockoutDuration)
                it = m_loginFailures.erase(it);
            else
                ++it;
        }
        const auto failure = m_loginFailures.find(key);
        if (failure != m_loginFailures.end() &&
            failure->second.lockedUntil > now)
            throw ValidationError("Invalid username or password.");
        if (failure == m_loginFailures.end() &&
            m_loginFailures.size() >= 4096)
            throw ValidationError("Invalid username or password.");
    }

    const auto credential = m_repository.findByUsername(username);
    const std::string verificationInput =
        password.size() <= 128 ? password : "invalid-overlong-password";
    const bool passwordMatches = m_passwordHasher.verifyPassword(
        verificationInput,
        credential && !credential->passwordHash.empty()
            ? credential->passwordHash : m_dummyHash);
    if (!credential || !passwordMatches)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        LoginFailures& failure = m_loginFailures[key];
        ++failure.attempts;
        failure.lastAttempt = now;
        if (failure.attempts >= kMaxFailedAttempts)
        {
            failure.attempts = 0;
            failure.lockedUntil = now + kLockoutDuration;
        }
        throw ValidationError("Invalid username or password.");
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_loginFailures.erase(key);
    }

    const std::string token = m_passwordHasher.generateToken();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_sessions[token] = Session{credential->user, now, now};
    }
    return {token, credential->user};
}

std::optional<User> AuthenticationService::getSessionLocked(
    const std::string& token, bool touch)
{
    if (token.empty())
        return std::nullopt;
    const auto found = m_sessions.find(token);
    if (found == m_sessions.end())
        return std::nullopt;

    const auto now = std::chrono::steady_clock::now();
    if (now - found->second.lastActivity >= kIdleTimeout ||
        now - found->second.createdAt >= kMaximumLifetime)
    {
        m_sessions.erase(found);
        return std::nullopt;
    }
    if (touch)
        found->second.lastActivity = now;
    return found->second.user;
}

std::optional<User> AuthenticationService::currentSession(
    const std::string& sessionToken)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return getSessionLocked(sessionToken, true);
}

void AuthenticationService::logout(const std::string& sessionToken)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_sessions.erase(sessionToken);
}

User AuthenticationService::updateMyProfile(
    const std::string& sessionToken, const std::string& rawFullName,
    const std::string& rawEmail)
{
    User user = requireCurrentUser(sessionToken);
    if (std::find(user.permissions.begin(), user.permissions.end(),
                  "account.profile.manage") == user.permissions.end())
        throw ValidationError("You are not authorized to perform this action.");
    const std::string fullName = trim(rawFullName);
    const std::string email = trim(rawEmail);
    if (fullName.empty() || fullName.size() > 150)
        throw ValidationError("Full name is required and must be at most 150 characters.");
    if (email.size() > 254 ||
        (!email.empty() &&
         (email.find('@') == std::string::npos ||
          email.find_first_of("\r\n\t ") != std::string::npos)))
        throw ValidationError("Enter a valid email address.");
    m_repository.updateProfile(user.id, fullName, email);
    user.fullName = fullName;
    user.email = email;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto& [token, session] : m_sessions)
        {
            if (session.user.id == user.id)
            {
                session.user.fullName = fullName;
                session.user.email = email;
            }
        }
    }
    return user;
}

void AuthenticationService::changePassword(
    const std::string& sessionToken, const std::string& currentPassword,
    const std::string& newPassword)
{
    const User user = requireCurrentUser(sessionToken);
    if (std::find(user.permissions.begin(), user.permissions.end(),
                  "account.password.change") == user.permissions.end())
        throw ValidationError("You are not authorized to perform this action.");
    if (newPassword.size() < 12 || newPassword.size() > 128)
        throw ValidationError("Password must be 12 to 128 characters.");
    const auto credential = m_repository.findByUsername(user.username);
    if (!credential ||
        !m_passwordHasher.verifyPassword(currentPassword,
                                         credential->passwordHash))
        throw ValidationError("Current password is incorrect.");
    m_repository.updatePassword(
        user.id, m_passwordHasher.hashPassword(newPassword));
    std::lock_guard<std::mutex> lock(m_mutex);
    m_sessions.clear();
}

std::string AuthenticationService::requiredPermission(
    const std::string& action)
{
    if (action == "get_notifications" ||
        action == "get_notification_count" ||
        action == "mark_notification_read" ||
        action == "mark_all_notifications_read")
        return {};
    if (action == "get_app_info")
        return {};
    if (action == "update_my_profile")
        return "account.profile.manage";
    if (action == "change_my_password")
        return "account.password.change";
    if (action == "get_dashboard")
        return "dashboard.view";
    if (action == "get_products" || action == "get_product")
        return "products.view";
    if (action == "create_product")
        return "products.create";
    if (action == "update_product")
        return "products.edit";
    if (action == "activate_product")
        return "products.edit";
    if (action == "deactivate_product")
        return "products.deactivate";
    if (action == "get_categories" || action == "list_categories")
        return "categories.view";
    if (action == "create_category")
        return "categories.create";
    if (action == "update_category")
        return "categories.edit";
    if (action == "deactivate_category")
        return "categories.deactivate";
    if (action == "list_suppliers" || action == "get_supplier")
        return "suppliers.view";
    if (action == "create_supplier")
        return "suppliers.create";
    if (action == "update_supplier")
        return "suppliers.edit";
    if (action == "deactivate_supplier")
        return "suppliers.deactivate";
    if (action == "get_stock_movements" || action == "get_stock_batches" ||
        action == "get_transactions")
        return "inventory.view";
    if (action == "record_stock_movement")
        return "inventory.manage";
    if (action == "search_customers" || action == "get_customer" ||
        action == "create_customer" ||
        action == "update_customer_verification" ||
        action == "update_customer_membership" ||
        action == "get_customer_transactions" ||
        action == "create_customer_transaction" ||
        action == "update_customer_transaction_status" ||
        action == "get_customer_payments" ||
        action == "update_customer_payment_status" ||
        action == "record_customer_payment")
        return "customers.manage";
    if (action == "list_firearms" || action == "get_firearm")
        return "firearms.manage";
    if (action == "create_firearm" || action == "update_firearm" ||
        action == "record_firearm_custody" ||
        action == "record_firearm_status" ||
        action == "record_firearm_inspection" ||
        action == "record_firearm_maintenance" ||
        action == "transfer_firearm" || action == "dispose_firearm" ||
        action == "issue_firearm" || action == "return_firearm")
        return "firearms.manage";
    if (action == "clear_firearm_service")
        return "firearms.clear_service";
    if (action == "list_purchase_orders" ||
        action == "get_purchase_order" ||
        action == "create_purchase_order" ||
        action == "approve_purchase_order" ||
        action == "receive_purchase_order" ||
        action == "cancel_purchase_order")
        return "purchases.manage";
    if (action == "get_report" || action == "get_report_options")
        return "reports.view";
    if (action == "get_staff_dashboard")
        return "staff.dashboard.view";
    if (action == "list_my_assignments" || action == "get_my_assignment")
        return "staff.assignments.view";
    if (action == "start_assignment" || action == "complete_assignment")
        return "staff.assignments.complete";
    if (action == "search_staff_records" || action == "get_staff_record" ||
        action == "get_staff_filter_options")
        return "staff.records.search";
    if (action == "get_staff_report")
        return "staff.reports.view";
    if (action == "create_assignment" || action == "list_assignments" ||
        action == "cancel_assignment" || action == "review_stock_count")
        return "assignments.manage";
    if (action == "get_users" || action == "create_user" ||
        action == "update_user" || action == "deactivate_user" ||
        action == "activate_user")
        return "users.manage";
    if (action == "assign_user_role")
        return "roles.manage";
    if (action == "get_role_permissions" ||
        action == "set_role_permissions")
        return "roles.manage";
    if (action == "get_audit_logs")
        return "audit.view";
    if (action == "get_system_health" ||
        action == "get_recent_application_errors")
        return "system.health.view";
    if (action == "get_system_settings")
        return "system.config.view";
    if (action == "update_system_settings")
        return "system.config.manage";
    if (action == "update_system_preferences")
        return "system.config.manage";
    if (action == "list_backups" || action == "create_backup")
        return "backup.manage";
    if (action == "restore_backup")
        return "backup.restore";
    return "unmapped.action";
}

User AuthenticationService::requireCurrentUser(
    const std::string& sessionToken)
{
    const auto user = currentSession(sessionToken);
    if (!user)
        throw ValidationError("Authentication required.");

    // Read grants again so role changes and account deactivation take effect
    // for existing sessions instead of waiting for the next login.
    const auto credential = m_repository.findByUsername(user->username);
    if (!credential)
        throw ValidationError("Authentication required.");
    return credential->user;
}

void AuthenticationService::authorize(
    const std::string& sessionToken, const std::string& action)
{
    const User user = requireCurrentUser(sessionToken);

    const bool firearmAction =
        action == "list_firearms" || action == "get_firearm" ||
        action == "create_firearm" || action == "update_firearm" ||
        action == "record_firearm_custody" ||
        action == "record_firearm_status" ||
        action == "record_firearm_inspection" ||
        action == "record_firearm_maintenance" ||
        action == "transfer_firearm" || action == "dispose_firearm" ||
        action == "issue_firearm" || action == "return_firearm" ||
        action == "clear_firearm_service";
    const bool customerAction =
        action == "search_customers" || action == "get_customer" ||
        action == "create_customer" ||
        action == "update_customer_verification" ||
        action == "update_customer_membership" ||
        action == "get_customer_transactions" ||
        action == "create_customer_transaction" ||
        action == "update_customer_transaction_status" ||
        action == "get_customer_payments" ||
        action == "update_customer_payment_status" ||
        action == "record_customer_payment";
    if ((firearmAction || customerAction) && user.role == "staff")
        throw ValidationError("You are not authorized to perform this action.");

    const std::string permission = requiredPermission(action);
    if (permission.empty())
        return;
    if (std::find(user.permissions.begin(), user.permissions.end(),
                  permission) == user.permissions.end())
        throw ValidationError("You are not authorized to perform this action.");
}

void AuthenticationService::createInitialAdministrator(
    const std::string& rawUsername, const std::string& password,
    const std::string& rawFullName)
{
    const std::string username = trim(rawUsername);
    const std::string fullName = trim(rawFullName);
    if (username.size() < 3 || username.size() > 100)
        throw ValidationError("Username must be 3 to 100 characters.");
    if (fullName.empty() || fullName.size() > 150)
        throw ValidationError("Full name is required and must be at most 150 characters.");
    if (password.size() < 12 || password.size() > 128)
        throw ValidationError("Password must be 12 to 128 characters.");

    const std::string hash = m_passwordHasher.hashPassword(password);
    m_repository.createInitialAdministrator(username, hash, fullName);
}
