#pragma once

#include <functional>

#include "application/DashboardService.h"
#include "desktop/MessageHandler.h"

using DashboardServiceProvider = std::function<DashboardService&()>;

// Registers get_dashboard.
void registerDashboardActions(MessageHandler& handler,
                              DashboardServiceProvider provider);
