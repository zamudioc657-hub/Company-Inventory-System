#pragma once

#include <functional>

#include "application/AuthenticationService.h"
#include "application/StockMovementService.h"
#include "desktop/MessageHandler.h"
#include "desktop/ProductActions.h"

using StockMovementServiceProvider = std::function<StockMovementService&()>;
using StockMovementUserProvider = std::function<User(const std::string&)>;

// userProvider resolves the signed-in user for ammunition issuances.
void registerStockMovementActions(MessageHandler& handler,
                                  StockMovementServiceProvider provider,
                                  ProductServiceProvider productProvider,
                                  StockMovementUserProvider userProvider = {});
