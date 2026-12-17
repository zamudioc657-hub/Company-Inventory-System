#pragma once

#include <functional>
#include <string>
#include <vector>

class SystemAdministrationService;
class MessageHandler;

using SystemAdministrationServiceProvider =
    std::function<SystemAdministrationService&()>;
using ApplicationErrorProvider =
    std::function<std::vector<std::string>()>;

void registerSystemAdministrationActions(
    MessageHandler& handler, SystemAdministrationServiceProvider provider,
    ApplicationErrorProvider errorProvider);
