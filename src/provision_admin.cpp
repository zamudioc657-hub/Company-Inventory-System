#include <conio.h>
#include <windows.h>

#include <iostream>
#include <string>

#include "application/AuthenticationService.h"
#include "application/PasswordHasher.h"
#include "data/DatabaseConnection.h"
#include "data/UserRepository.h"

namespace
{
    std::string readHidden(const char* prompt)
    {
        std::cout << prompt;
        std::string value;
        for (;;)
        {
            const int key = _getch();
            if (key == '\r' || key == '\n')
            {
                std::cout << '\n';
                return value;
            }
            if (key == 3)
                throw std::runtime_error("Input cancelled.");
            if (key == '\b')
            {
                if (!value.empty())
                {
                    SecureZeroMemory(&value.back(), 1);
                    value.pop_back();
                }
                continue;
            }
            if (key >= 32 && key <= 126 && value.size() < 129)
            {
                value.push_back(static_cast<char>(key));
                std::cout << '*';
            }
        }
    }

    void clear(std::string& value)
    {
        if (!value.empty())
            SecureZeroMemory(&value[0], value.size());
        value.clear();
    }
}

int main()
{
    std::string password;
    std::string confirmation;
    try
    {
        std::cout << "Create the initial Company Inventory administrator.\n"
                  << "Database connection settings must be configured using "
                     "INVENTORY_DB_* environment variables.\n\n";
        std::string username;
        std::string fullName;
        std::cout << "Username: ";
        std::getline(std::cin, username);
        std::cout << "Full name: ";
        std::getline(std::cin, fullName);
        password = readHidden("Password (12-128 characters): ");
        confirmation = readHidden("Confirm password: ");
        if (password != confirmation)
            throw std::runtime_error("Passwords do not match.");
        clear(confirmation);

        PasswordHasher passwordHasher;
        DatabaseConnection database(DatabaseConfig::fromEnvironment());
        database.connect();
        UserRepository repository(database);
        AuthenticationService authentication(repository, passwordHasher);
        authentication.createInitialAdministrator(
            username, password, fullName);
        clear(password);
        std::cout << "Administrator account created. You can now sign in.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        clear(password);
        clear(confirmation);
        std::cerr << "Could not create administrator: " << error.what() << '\n';
        return 1;
    }
}
