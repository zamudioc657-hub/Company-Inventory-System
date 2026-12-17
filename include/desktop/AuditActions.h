#pragma once

#include <functional>

#include "application/AuthenticationService.h"

class AuditService;
class MessageHandler;

using AuditServiceProvider = std::function<AuditService&()>;
using AuditAuthenticationProvider =
    std::function<AuthenticationService&()>;

void registerAuditActions(MessageHandler& handler,
                          AuditServiceProvider provider,
                          AuditAuthenticationProvider authentication);
