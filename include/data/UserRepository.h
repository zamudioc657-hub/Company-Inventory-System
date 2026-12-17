#pragma once

#include "data/IUserManagementRepository.h"
#include "data/IUserRepository.h"

class DatabaseConnection;

class UserRepository : public IUserRepository,
                       public IUserManagementRepository
{
public:
    explicit UserRepository(DatabaseConnection& db);

    std::optional<UserCredential> findByUsername(
        const std::string& username) override;
    void createInitialAdministrator(
        const std::string& username, const std::string& passwordHash,
        const std::string& fullName) override;
    void updateProfile(int userId, const std::string& fullName,
                       const std::string& email) override;
    void updatePassword(int userId, const std::string& passwordHash) override;

    std::vector<UserAccount> listUsers() override;
    std::optional<UserAccount> findById(int userId) override;
    bool usernameExists(const std::string& username) override;
    std::vector<std::string> listRoles() override;
    std::vector<std::pair<std::string, std::vector<std::string>>>
        listRolePermissions() override;
    void setRolePermissions(
        const std::string& role,
        const std::vector<std::string>& permissions) override;
    int createUser(const std::string& username,
                   const std::string& passwordHash,
                   const std::string& fullName,
                   const std::string& email,
                   const std::string& role) override;
    void updateFullName(int userId, const std::string& fullName) override;
    void updateAccountProfile(int userId, const std::string& fullName,
                              const std::string& email) override;
    void deactivateUser(int userId) override;
    void activateUser(int userId) override;
    void setRole(int userId, const std::string& role) override;

private:
    DatabaseConnection& m_db;
};
