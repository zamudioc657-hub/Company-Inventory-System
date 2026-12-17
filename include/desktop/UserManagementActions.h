#pragma once

#include <functional>

#include "application/UserManagementService.h"
#include "desktop/AuthenticationActions.h"
#include "desktop/MessageHandler.h"

using UserManagementServiceProvider =
    std::function<UserManagementService&()>;

void registerUserManagementActions(
    MessageHandler& handler, UserManagementServiceProvider provider,
    AuthenticationServiceProvider authentication);
