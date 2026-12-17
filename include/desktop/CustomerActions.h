#pragma once

#include <functional>

#include "application/CustomerService.h"
#include "application/AuthenticationService.h"
#include "desktop/MessageHandler.h"

using CustomerServiceProvider = std::function<CustomerService&()>;
using CustomerUserProvider =
    std::function<User(const std::string& sessionToken)>;

void registerCustomerActions(MessageHandler& handler,
                             CustomerServiceProvider serviceProvider,
                             CustomerUserProvider userProvider);
