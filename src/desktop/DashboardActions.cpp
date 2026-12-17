#include "desktop/DashboardActions.h"

#include <string>

void registerDashboardActions(MessageHandler& handler,
                              DashboardServiceProvider provider)
{
    handler.registerAction(
        "get_dashboard",
        [provider](const json::Value&) -> std::string
        {
            const DashboardStats s = provider().getStats();

            std::string out =
                "{\"totalProducts\":" + std::to_string(s.totalProducts) +
                ",\"activeProducts\":" + std::to_string(s.activeProducts) +
                ",\"lowStockProducts\":" + std::to_string(s.lowStockProducts) +
                ",\"totalSuppliers\":" + std::to_string(s.totalSuppliers) +
                ",\"totalCategories\":" + std::to_string(s.totalCategories) +
                ",\"criticalStockProducts\":" +
                std::to_string(s.criticalStockProducts) +
                ",\"totalStockValue\":" + json::quote(s.totalStockValue) +
                ",\"lowStock\":[";

            bool first = true;
            for (const LowStockItem& item : s.lowStock)
            {
                if (!first) out += ',';
                first = false;
                out += "{\"id\":" + std::to_string(item.id) +
                       ",\"sku\":" + json::quote(item.sku) +
                       ",\"name\":" + json::quote(item.name) +
                       ",\"quantity\":" + std::to_string(item.quantity) +
                       ",\"reorderLevel\":" + std::to_string(item.reorderLevel) +
                       "}";
            }
            out += "],\"criticalStock\":[";
            first = true;
            for (const LowStockItem& item : s.criticalStock)
            {
                if (!first) out += ',';
                first = false;
                out += "{\"id\":" + std::to_string(item.id) +
                       ",\"sku\":" + json::quote(item.sku) +
                       ",\"name\":" + json::quote(item.name) +
                       ",\"quantity\":" + std::to_string(item.quantity) +
                       ",\"reorderLevel\":" + std::to_string(item.reorderLevel) +
                       "}";
            }

            out += "],\"recentlyAddedProducts\":[";
            first = true;
            for (const RecentProduct& product : s.recentlyAddedProducts)
            {
                if (!first) out += ',';
                first = false;
                out += "{\"id\":" + std::to_string(product.id) +
                       ",\"sku\":" + json::quote(product.sku) +
                       ",\"name\":" + json::quote(product.name) +
                       ",\"quantity\":" + std::to_string(product.quantity) +
                       ",\"createdAt\":" + json::quote(product.createdAt) +
                       "}";
            }

            out += "],\"recentMovements\":[";
            first = true;
            for (const RecentStockMovement& movement : s.recentMovements)
            {
                if (!first) out += ',';
                first = false;
                out += "{\"id\":" + std::to_string(movement.id) +
                       ",\"productId\":" + std::to_string(movement.productId) +
                       ",\"productName\":" + json::quote(movement.productName) +
                       ",\"sku\":" + json::quote(movement.sku) +
                       ",\"type\":" + json::quote(movement.type) +
                       ",\"quantityChange\":" +
                       std::to_string(movement.quantityChange) +
                       ",\"referenceNumber\":" +
                       json::quote(movement.referenceNumber) +
                       ",\"createdAt\":" + json::quote(movement.createdAt) +
                       "}";
            }

            out += "],\"movementSummaries\":[";
            first = true;
            for (const MovementSummary& summary : s.movementSummaries)
            {
                if (!first) out += ',';
                first = false;
                out += "{\"type\":" + json::quote(summary.type) +
                       ",\"count\":" + std::to_string(summary.count) +
                       ",\"units\":" + std::to_string(summary.units) + "}";
            }
            return out + "]}";
        });
}
