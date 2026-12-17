#pragma once

#include <functional>

#include "application/AssignmentService.h"
#include "desktop/AuthenticationActions.h"
#include "desktop/MessageHandler.h"

using AssignmentServiceProvider = std::function<AssignmentService&()>;

// Registers the Staff workflow actions (dashboard, assigned work, record
// search, task completion, staff reports) and the administrator actions that
// create and cancel assignments. The acting user is always resolved from the
// session token; request fields never name the acting user.
void registerAssignmentActions(MessageHandler& handler,
                               AssignmentServiceProvider provider,
                               AuthenticationServiceProvider authentication);
