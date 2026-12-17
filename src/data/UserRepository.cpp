#include "data/UserRepository.h"

#include <mariadb/conncpp.hpp>

#include <algorithm>
#include <exception>
#include <memory>

#include "data/DatabaseConnection.h"
#include "data/RepositoryErrors.h"

namespace
{
    [[noreturn]] void translate(sql::SQLException& error)
    {
        if (error.getErrorCode() == 1062)
            throw ConstraintViolation("That username already exists.");
        throw DatabaseError(std::string("Database error: ") + error.what());
    }

    template <class F>
    auto guarded(F&& operation) -> decltype(operation())
    {
        try
        {
            return operation();
        }
        catch (sql::SQLException& error)
        {
            translate(error);
        }
    }

    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }

    void rollbackAndRestore(sql::Connection& connection,
                            std::exception_ptr failure)
    {
        try
        {
            connection.rollback();
        }
        catch (const sql::SQLException& error)
        {
            throw DatabaseError(
                std::string("User setup rollback failed: ") + error.what());
        }
        try
        {
            connection.setAutoCommit(true);
        }
        catch (const sql::SQLException& error)
        {
            throw DatabaseError(
                std::string("Could not restore database transaction mode: ") +
                error.what());
        }
        std::rethrow_exception(failure);
    }

    template <class F>
    void inTransaction(sql::Connection& connection, F&& operation)
    {
        connection.setAutoCommit(false);
        try
        {
            operation();
            connection.commit();
            connection.setAutoCommit(true);
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    }

    constexpr const char* kAccountSelect =
        "SELECT u.user_id, u.username, u.full_name, u.is_active, "
        "COALESCE(MIN(r.role_name), ''), COALESCE(u.email, ''), "
        "DATE_FORMAT(u.created_at, '%Y-%m-%d %H:%i:%s') "
        "FROM users u "
        "LEFT JOIN user_roles ur ON ur.user_id = u.user_id "
        "LEFT JOIN roles r ON r.role_id = ur.role_id ";

    UserAccount readAccount(sql::ResultSet& result)
    {
        UserAccount account;
        account.id = result.getInt(1);
        account.username = str(result.getString(2));
        account.fullName = str(result.getString(3));
        account.active = result.getBoolean(4);
        account.role = str(result.getString(5));
        account.email = str(result.getString(6));
        account.createdAt = str(result.getString(7));
        return account;
    }

    int requireRoleId(sql::Connection& connection, const std::string& role)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT role_id FROM roles WHERE role_name = ?"));
        statement->setString(1, role);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw ConstraintViolation("That role does not exist.");
        return result->getInt(1);
    }

    void insertRole(sql::Connection& connection, int userId, int roleId)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "INSERT INTO user_roles (user_id, role_id) VALUES (?, ?)"));
        statement->setInt(1, userId);
        statement->setInt(2, roleId);
        statement->executeUpdate();
    }

    // Must run inside a transaction. Locks the active Super Admin rows so two
    // installations cannot remove the last two at the same time.
    void requireAnotherSuperAdmin(sql::Connection& connection, int userId)
    {
        std::unique_ptr<sql::Statement> statement(connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery(
            "SELECT u.user_id FROM users u "
            "JOIN user_roles ur ON ur.user_id = u.user_id "
            "JOIN roles r ON r.role_id = ur.role_id "
            "WHERE r.role_name = 'super_admin' AND u.is_active = TRUE "
            "FOR UPDATE"));
        bool isTarget = false;
        bool hasOther = false;
        while (result->next())
        {
            if (result->getInt(1) == userId)
                isTarget = true;
            else
                hasOther = true;
        }
        if (isTarget && !hasOther)
            throw ConstraintViolation(
                "At least one active Super Admin is required.");
    }
}

UserRepository::UserRepository(DatabaseConnection& db) : m_db(db) {}

std::optional<UserCredential> UserRepository::findByUsername(
    const std::string& username)
{
    return guarded([&]() -> std::optional<UserCredential>
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT u.user_id, u.username, u.password_hash, u.full_name, "
                "r.role_name, p.permission_name, COALESCE(u.email, '') "
                "FROM users u "
                "LEFT JOIN user_roles ur ON ur.user_id = u.user_id "
                "LEFT JOIN roles r ON r.role_id = ur.role_id "
                "LEFT JOIN role_permissions rp ON rp.role_id = r.role_id "
                "LEFT JOIN permissions p ON p.permission_id = rp.permission_id "
                "WHERE u.username = ? AND u.is_active = TRUE "
                "ORDER BY r.role_name, p.permission_name"));
        statement->setString(1, username);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            return std::nullopt;

        UserCredential credential;
        credential.user.id = result->getInt(1);
        credential.user.username = str(result->getString(2));
        credential.passwordHash = str(result->getString(3));
        credential.user.fullName = str(result->getString(4));
        do
        {
            const std::string role = str(result->getString(5));
            const std::string permission = str(result->getString(6));
            credential.user.email = str(result->getString(7));
            if (credential.user.role.empty() && !role.empty())
                credential.user.role = role;
            if (!permission.empty() &&
                std::find(credential.user.permissions.begin(),
                          credential.user.permissions.end(), permission) ==
                    credential.user.permissions.end())
                credential.user.permissions.push_back(permission);
        } while (result->next());

        if (credential.user.role.empty())
            throw DatabaseError(
                "The user account does not have an assigned role.");
        return credential;
    });
}

void UserRepository::createInitialAdministrator(
    const std::string& username, const std::string& passwordHash,
    const std::string& fullName)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);
        try
        {
            int administratorRoleId = 0;
            {
                std::unique_ptr<sql::PreparedStatement> roleStatement(
                    connection.prepareStatement(
                        "SELECT role_id FROM roles "
                        "WHERE role_name = 'super_admin' FOR UPDATE"));
                std::unique_ptr<sql::ResultSet> roleResult(
                    roleStatement->executeQuery());
                if (!roleResult->next())
                    throw DatabaseError(
                        "Authentication roles are not installed. "
                        "Apply migrations 003_authentication.sql and "
                        "004_roles_permissions.sql.");
                administratorRoleId = roleResult->getInt(1);
            }

            {
                std::unique_ptr<sql::Statement> countStatement(
                    connection.createStatement());
                std::unique_ptr<sql::ResultSet> countResult(
                    countStatement->executeQuery("SELECT COUNT(*) FROM users"));
                if (!countResult->next() || countResult->getInt(1) != 0)
                    throw ConstraintViolation(
                        "An administrator has already been provisioned.");
            }

            int userId = 0;
            {
                std::unique_ptr<sql::PreparedStatement> insertUser(
                    connection.prepareStatement(
                        "INSERT INTO users "
                        "(username, password_hash, full_name) VALUES (?, ?, ?)"));
                insertUser->setString(1, username);
                insertUser->setString(2, passwordHash);
                insertUser->setString(3, fullName);
                insertUser->executeUpdate();

                std::unique_ptr<sql::Statement> idStatement(
                    connection.createStatement());
                std::unique_ptr<sql::ResultSet> idResult(
                    idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
                if (!idResult->next())
                    throw DatabaseError("Could not read the new user id.");
                userId = idResult->getInt(1);
            }

            {
                std::unique_ptr<sql::PreparedStatement> assignRole(
                    connection.prepareStatement(
                        "INSERT INTO user_roles (user_id, role_id) "
                        "VALUES (?, ?)"));
                assignRole->setInt(1, userId);
                assignRole->setInt(2, administratorRoleId);
                assignRole->executeUpdate();
            }

            connection.commit();
            connection.setAutoCommit(true);
        }
        catch (...)
        {
            rollbackAndRestore(connection, std::current_exception());
        }
    });
}

void UserRepository::updateProfile(int userId, const std::string& fullName,
                                   const std::string& email)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE users SET full_name = ?, email = ? WHERE user_id = ?"));
        statement->setString(1, fullName);
        if (email.empty())
            statement->setNull(2, sql::Types::VARCHAR);
        else
            statement->setString(2, email);
        statement->setInt(3, userId);
        if (statement->executeUpdate() != 1)
            throw ConstraintViolation("User not found.");
    });
}

void UserRepository::updatePassword(int userId,
                                    const std::string& passwordHash)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE users SET password_hash = ? WHERE user_id = ?"));
        statement->setString(1, passwordHash);
        statement->setInt(2, userId);
        if (statement->executeUpdate() != 1)
            throw ConstraintViolation("User not found.");
    });
}

std::vector<UserAccount> UserRepository::listUsers()
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kAccountSelect) +
                "GROUP BY u.user_id, u.username, u.full_name, u.is_active, "
                "u.email, u.created_at "
                "ORDER BY u.username"));
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        std::vector<UserAccount> accounts;
        while (result->next())
            accounts.push_back(readAccount(*result));
        return accounts;
    });
}

std::optional<UserAccount> UserRepository::findById(int userId)
{
    return guarded([&]() -> std::optional<UserAccount>
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kAccountSelect) +
                "WHERE u.user_id = ? "
                "GROUP BY u.user_id, u.username, u.full_name, u.is_active, "
                "u.email, u.created_at"));
        statement->setInt(1, userId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            return std::nullopt;
        return readAccount(*result);
    });
}

bool UserRepository::usernameExists(const std::string& username)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT 1 FROM users WHERE username = ?"));
        statement->setString(1, username);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        return static_cast<bool>(result->next());
    });
}

std::vector<std::string> UserRepository::listRoles()
{
    return guarded([&]
    {
        std::unique_ptr<sql::Statement> statement(m_db.get().createStatement());
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery(
            "SELECT role_name FROM roles ORDER BY role_name"));
        std::vector<std::string> roles;
        while (result->next())
            roles.push_back(str(result->getString(1)));
        return roles;
    });
}

std::vector<std::pair<std::string, std::vector<std::string>>>
UserRepository::listRolePermissions()
{
    return guarded([&]
    {
        std::unique_ptr<sql::Statement> statement(m_db.get().createStatement());
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery(
            "SELECT r.role_name, p.permission_name "
            "FROM roles r LEFT JOIN role_permissions rp "
            "ON rp.role_id = r.role_id LEFT JOIN permissions p "
            "ON p.permission_id = rp.permission_id "
            "ORDER BY r.role_name, p.permission_name"));
        std::vector<std::pair<std::string, std::vector<std::string>>> roles;
        std::string currentRole;
        while (result->next())
        {
            const std::string role = str(result->getString(1));
            const std::string permission = str(result->getString(2));
            if (role != currentRole)
            {
                roles.emplace_back(role, std::vector<std::string>{});
                currentRole = role;
            }
            if (!permission.empty())
                roles.back().second.push_back(permission);
        }
        return roles;
    });
}

void UserRepository::setRolePermissions(
    const std::string& role, const std::vector<std::string>& permissions)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        inTransaction(connection, [&]
        {
            const int roleId = requireRoleId(connection, role);
            std::unique_ptr<sql::PreparedStatement> remove(
                connection.prepareStatement(
                    "DELETE FROM role_permissions WHERE role_id = ?"));
            remove->setInt(1, roleId);
            remove->executeUpdate();
            for (const std::string& permission : permissions)
            {
                std::unique_ptr<sql::PreparedStatement> insert(
                    connection.prepareStatement(
                        "INSERT INTO role_permissions "
                        "(role_id, permission_id) "
                        "SELECT ?, permission_id FROM permissions "
                        "WHERE permission_name = ?"));
                insert->setInt(1, roleId);
                insert->setString(2, permission);
                if (insert->executeUpdate() != 1)
                    throw ConstraintViolation("Unknown permission.");
            }
        });
    });
}

int UserRepository::createUser(
    const std::string& username, const std::string& passwordHash,
    const std::string& fullName, const std::string& email,
    const std::string& role)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        int userId = 0;
        inTransaction(connection, [&]
        {
            const int roleId = requireRoleId(connection, role);
            std::unique_ptr<sql::PreparedStatement> insertUser(
                connection.prepareStatement(
                    "INSERT INTO users "
                    "(username, password_hash, full_name, email) "
                    "VALUES (?, ?, ?, ?)"));
            insertUser->setString(1, username);
            insertUser->setString(2, passwordHash);
            insertUser->setString(3, fullName);
            if (email.empty())
                insertUser->setNull(4, sql::Types::VARCHAR);
            else
                insertUser->setString(4, email);
            insertUser->executeUpdate();

            std::unique_ptr<sql::Statement> idStatement(
                connection.createStatement());
            std::unique_ptr<sql::ResultSet> idResult(
                idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
            if (!idResult->next())
                throw DatabaseError("Could not read the new user id.");
            userId = idResult->getInt(1);
            insertRole(connection, userId, roleId);
        });
        return userId;
    });
}

void UserRepository::updateFullName(int userId, const std::string& fullName)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE users SET full_name = ? WHERE user_id = ?"));
        statement->setString(1, fullName);
        statement->setInt(2, userId);
        statement->executeUpdate();
    });
}

void UserRepository::updateAccountProfile(int userId,
                                          const std::string& fullName,
                                          const std::string& email)
{
    updateProfile(userId, fullName, email);
}

void UserRepository::deactivateUser(int userId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        inTransaction(connection, [&]
        {
            requireAnotherSuperAdmin(connection, userId);
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE users SET is_active = FALSE WHERE user_id = ?"));
            statement->setInt(1, userId);
            statement->executeUpdate();
        });
    });
}

void UserRepository::activateUser(int userId)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE users SET is_active = TRUE WHERE user_id = ?"));
        statement->setInt(1, userId);
        if (statement->executeUpdate() != 1)
            throw ConstraintViolation("User not found.");
    });
}

void UserRepository::setRole(int userId, const std::string& role)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        inTransaction(connection, [&]
        {
            const int roleId = requireRoleId(connection, role);
            if (role != "super_admin")
                requireAnotherSuperAdmin(connection, userId);
            std::unique_ptr<sql::PreparedStatement> remove(
                connection.prepareStatement(
                    "DELETE FROM user_roles WHERE user_id = ?"));
            remove->setInt(1, userId);
            remove->executeUpdate();
            insertRole(connection, userId, roleId);
        });
    });
}
