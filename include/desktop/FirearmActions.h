#pragma once

#include <functional>

#include "application/AuthenticationService.h"
#include "application/FirearmService.h"
#include "desktop/MessageHandler.h"

using FirearmServiceProvider = std::function<FirearmService&()>;
using FirearmUserProvider = std::function<User(const std::string&)>;

void registerFirearmActions(MessageHandler& handler,
                            FirearmServiceProvider serviceProvider,
                            FirearmUserProvider userProvider);
