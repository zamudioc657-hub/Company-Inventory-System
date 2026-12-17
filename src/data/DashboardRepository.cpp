#include "data/DashboardRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>

#include "data/DatabaseConnection.h"

DashboardRepository::DashboardRepository(DatabaseConnection& db) : m_db(db) {}

DashboardStats DashboardRepository::getStats()
{
    try
    {
        sql::Connection& conn = m_db.get();
        DashboardStats stats;

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT COUNT(*), "
                "       COUNT(CASE WHEN is_active THEN 1 END), "
                "       COUNT(CASE WHEN is_active AND quantity <= reorder_level "
                "                  THEN 1 END) "
                "FROM products"));
            if (rs->next())
            {
                stats.totalProducts = rs->getInt(1);
                stats.activeProducts = rs->getInt(2);
                stats.lowStockProducts = rs->getInt(3);
            }
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(
                st->executeQuery("SELECT COUNT(*) FROM suppliers"));
            if (rs->next())
                stats.totalSuppliers = rs->getInt(1);
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(
                st->executeQuery("SELECT COUNT(*) FROM categories"));
            if (rs->next())
                stats.totalCategories = rs->getInt(1);
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT COALESCE(CAST(SUM(unit_price * quantity) "
                "AS DECIMAL(38,2)), 0.00) "
                "FROM products WHERE is_active"));
            if (rs->next())
                stats.totalStockValue = rs->getString(1).c_str();
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT COUNT(*) FROM products "
                "WHERE is_active AND quantity = 0"));
            if (rs->next())
                stats.criticalStockProducts = rs->getInt(1);
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT product_id, sku, product_name, quantity, reorder_level "
                "FROM products "
                "WHERE is_active AND quantity <= reorder_level "
                "ORDER BY (quantity - reorder_level), product_name "
                "LIMIT 10"));
            while (rs->next())
            {
                LowStockItem item;
                item.id = rs->getInt(1);
                item.sku = rs->getString(2).c_str();
                item.name = rs->getString(3).c_str();
                item.quantity = rs->getInt(4);
                item.reorderLevel = rs->getInt(5);
                stats.lowStock.push_back(std::move(item));
            }
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT product_id, sku, product_name, quantity, "
                "DATE_FORMAT(created_at, '%Y-%m-%d %H:%i:%s') "
                "FROM products WHERE is_active "
                "ORDER BY created_at DESC, product_id DESC LIMIT 10"));
            while (rs->next())
            {
                RecentProduct product;
                product.id = rs->getInt(1);
                product.sku = rs->getString(2).c_str();
                product.name = rs->getString(3).c_str();
                product.quantity = rs->getInt(4);
                product.createdAt = rs->getString(5).c_str();
                stats.recentlyAddedProducts.push_back(std::move(product));
            }
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT p.product_id, p.sku, p.product_name, p.quantity, "
                "p.reorder_level "
                "FROM products p "
                "WHERE p.is_active AND p.quantity = 0 "
                "ORDER BY p.product_name, p.product_id LIMIT 10"));
            while (rs->next())
            {
                LowStockItem item;
                item.id = rs->getInt(1);
                item.sku = rs->getString(2).c_str();
                item.name = rs->getString(3).c_str();
                item.quantity = rs->getInt(4);
                item.reorderLevel = rs->getInt(5);
                stats.criticalStock.push_back(std::move(item));
            }
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT m.movement_id, m.product_id, p.product_name, p.sku, "
                "m.movement_type, m.quantity_change, m.reference_no, "
                "DATE_FORMAT(m.created_at, '%Y-%m-%d %H:%i:%s') "
                "FROM stock_movements m "
                "JOIN products p ON p.product_id = m.product_id "
                "ORDER BY m.created_at DESC, m.movement_id DESC LIMIT 10"));
            while (rs->next())
            {
                RecentStockMovement movement;
                movement.id = rs->getInt(1);
                movement.productId = rs->getInt(2);
                movement.productName = rs->getString(3).c_str();
                movement.sku = rs->getString(4).c_str();
                movement.type = rs->getString(5).c_str();
                movement.quantityChange = rs->getInt(6);
                movement.referenceNumber = rs->getString(7).c_str();
                movement.createdAt = rs->getString(8).c_str();
                stats.recentMovements.push_back(std::move(movement));
            }
        }

        {
            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(st->executeQuery(
                "SELECT movement_type, COUNT(*), "
                "COALESCE(SUM(ABS(quantity_change)), 0) "
                "FROM stock_movements GROUP BY movement_type "
                "ORDER BY FIELD(movement_type, 'IN', 'OUT', 'ADJUSTMENT')"));
            while (rs->next())
            {
                MovementSummary summary;
                summary.type = rs->getString(1).c_str();
                summary.count = rs->getInt(2);
                summary.units = rs->getInt64(3);
                stats.movementSummaries.push_back(std::move(summary));
            }
        }

        return stats;
    }
    catch (sql::SQLException& ex)
    {
        throw DatabaseError(std::string("Database error: ") + ex.what());
    }
}
