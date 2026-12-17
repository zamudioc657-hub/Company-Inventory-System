#pragma once

#include <functional>

#include "application/SupplierService.h"
#include "desktop/MessageHandler.h"

using SupplierServiceProvider = std::function<SupplierService&()>;

void registerSupplierActions(MessageHandler& handler,
                             SupplierServiceProvider provider);
