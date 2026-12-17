#pragma once

#include <functional>

class SystemSettingsService;
class MessageHandler;

using SystemSettingsServiceProvider =
    std::function<SystemSettingsService&()>;

void registerSystemSettingsActions(
    MessageHandler& handler, SystemSettingsServiceProvider provider);
