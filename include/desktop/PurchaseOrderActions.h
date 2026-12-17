#pragma once

#include <functional>

#include "application/PurchaseOrderService.h"
#include "application/AuthenticationService.h"
#include "desktop/MessageHandler.h"
#include "desktop/ProductActions.h"

using PurchaseOrderServiceProvider = std::function<PurchaseOrderService&()>;
using PurchaseOrderUserProvider =
    std::function<User(const std::string& sessionToken)>;

void registerPurchaseOrderActions(
    MessageHandler& handler, PurchaseOrderServiceProvider serviceProvider,
    PurchaseOrderUserProvider userProvider,
    ProductServiceProvider productProvider = {});
