#pragma once

#include <functional>

#include "application/NotificationService.h"
#include "desktop/AuthenticationActions.h"
#include "desktop/MessageHandler.h"

using NotificationServiceProvider = std::function<NotificationService&()>;

void registerNotificationActions(
    MessageHandler& handler, NotificationServiceProvider provider,
    AuthenticationServiceProvider authentication);
