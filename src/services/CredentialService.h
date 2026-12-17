#pragma once

#include <string>

#include "../config/AppConfig.h"
#include "../repositories/NotificationRepository.h"
#include "../repositories/UserRepository.h"
#include "AuthService.h"

class CredentialService {
public:
    CredentialService(UserRepository& users, NotificationRepository& notices, AuthService& auth, const AppConfig&)
        : users_(users), notices_(notices), auth_(auth) {}

    void signedIn(long long userId);
    void forget(long long userId);  // someone else set the password: drop the copy and the PIN

    bool hasPin(long long userId) { return !users_.pinHash(userId).empty(); }

    // setting or changing the PIN needs the password, so an unattended screen cannot be used to set one
    void setPin(long long userId, const std::string& password, const std::string& pin);
    // five wrong PINs in a row remove the PIN, so four digits cannot be guessed through
    bool recordPinFailure(long long userId);
    void confirmPin(long long userId, const std::string& pin);  // throws 400 unless it is the user's PIN

private:

    UserRepository& users_;
    NotificationRepository& notices_;
    AuthService& auth_;

};
