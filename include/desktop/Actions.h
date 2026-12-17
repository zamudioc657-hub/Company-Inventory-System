#pragma once

#include "desktop/MessageHandler.h"

// Registers every action that JavaScript may call. Each action should
// delegate to an application service (never to the database directly).
void registerActions(MessageHandler& handler);

// Adds the namespaced names (users.list, roles.permissions.get, ...) as
// aliases of the existing actions. Call after every other registerXActions().
void registerActionAliases(MessageHandler& handler);
