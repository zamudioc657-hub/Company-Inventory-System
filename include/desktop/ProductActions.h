#pragma once

#include <functional>

#include "application/ProductService.h"
#include "desktop/MessageHandler.h"

// Supplies the ProductService when an action runs. It may throw (for example
// when the database is unreachable); the message is reported to JavaScript.
// Resolving the service lazily lets the app start even if MariaDB is down.
using ProductServiceProvider = std::function<ProductService&()>;

// Registers get_products, get_product, create_product, update_product,
// deactivate_product and get_categories.
//
// Flow: JavaScript -> MessageHandler -> these actions -> ProductService ->
// ProductRepository -> MariaDB. Actions only convert JSON <-> Product and
// never touch the repository or SQL.
void registerProductActions(MessageHandler& handler,
                            ProductServiceProvider provider);
