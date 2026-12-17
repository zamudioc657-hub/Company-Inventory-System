#pragma once

#include <functional>

#include "application/CategoryService.h"
#include "desktop/MessageHandler.h"

using CategoryServiceProvider = std::function<CategoryService&()>;

void registerCategoryActions(MessageHandler& handler,
                             CategoryServiceProvider provider);
