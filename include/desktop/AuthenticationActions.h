#pragma once

#include <functional>

#include "application/AuthenticationService.h"
#include "desktop/MessageHandler.h"

using AuthenticationServiceProvider =
    std::function<AuthenticationService&()>;

void registerAuthenticationActions(MessageHandler& handler,
                                    AuthenticationServiceProvider provider);

// Makes the handler require a session with the matching permission for every
// action except the public ones (sign-in, session and application info).
void installAuthorization(MessageHandler& handler,
                          AuthenticationServiceProvider provider);
