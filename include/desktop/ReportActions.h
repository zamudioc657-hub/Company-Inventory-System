#pragma once

#include <functional>

#include "application/ReportService.h"
#include "desktop/MessageHandler.h"

using ReportServiceProvider = std::function<ReportService&()>;

// Registers get_report, get_report_options and get_transactions.
void registerReportActions(MessageHandler& handler,
                           ReportServiceProvider provider);
