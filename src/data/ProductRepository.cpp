#include "data/ProductRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>
#include <utility>

#include "data/ConcurrencyErrors.h"
#include "data/DatabaseConnection.h"

namespace
{
    constexpr const char* kSelectProduct =
        "SELECT p.product_id, p.sku, p.product_name, p.description, "
        "       p.category_id, c.category_name, p.supplier_id, "
        "       s.supplier_name, s.is_active, "
        "       p.unit_price, p.quantity, p.reorder_level, p.is_active, "
        "       DATE_FORMAT(p.created_at, '%Y-%m-%d %H:%i:%s'), "
        "       DATE_FORMAT(p.updated_at, '%Y-%m-%d %H:%i:%s'), "
        "       a.product_id, a.manufacturer, a.caliber, a.product_type, "
        "       a.packaging_unit, a.units_per_package, a.supplier_reference, "
        "       a.documentation_reference, a.storage_location, "
        "       a.regulatory_classification "
        "FROM products p "
        "LEFT JOIN categories c ON c.category_id = p.category_id "
        "LEFT JOIN suppliers s ON s.supplier_id = p.supplier_id "
        "LEFT JOIN ammunition_details a ON a.product_id = p.product_id ";

    void saveAmmunitionDetails(sql::Connection& connection, int productId,
                               const std::optional<AmmunitionDetails>& details)
    {
        if (!details)
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "DELETE FROM ammunition_details WHERE product_id = ?"));
            statement->setInt(1, productId);
            statement->executeUpdate();
            return;
        }

        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "INSERT INTO ammunition_details "
                "(product_id, manufacturer, caliber, product_type, "
                "packaging_unit, units_per_package, supplier_reference, "
                "documentation_reference, storage_location, "
                "regulatory_classification) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                "ON DUPLICATE KEY UPDATE manufacturer = VALUES(manufacturer), "
                "caliber = VALUES(caliber), product_type = VALUES(product_type), "
                "packaging_unit = VALUES(packaging_unit), "
                "units_per_package = VALUES(units_per_package), "
                "supplier_reference = VALUES(supplier_reference), "
                "documentation_reference = VALUES(documentation_reference), "
                "storage_location = VALUES(storage_location), "
                "regulatory_classification = VALUES(regulatory_classification)"));
        statement->setInt(1, productId);
        statement->setString(2, details->manufacturer);
        statement->setString(3, details->caliber);
        statement->setString(4, details->productType);
        statement->setString(5, details->packagingUnit);
        statement->setInt(6, details->unitsPerPackage);
        statement->setString(7, details->supplierReference);
        statement->setString(8, details->documentationReference);
        statement->setString(9, details->storageLocation);
        statement->setString(10, details->regulatoryClassification);
        statement->executeUpdate();
    }

    void requireActiveSupplier(sql::Connection& connection,
                               const std::optional<int>& supplierId)
    {
        if (!supplierId)
            return;

        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT 1 FROM suppliers "
                "WHERE supplier_id = ? AND is_active = TRUE LIMIT 1"));
        statement->setInt(1, *supplierId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw ConstraintViolation(
                "The selected supplier does not exist or is inactive.");
    }

    [[noreturn]] void translate(sql::SQLException& ex)
    {
        throwIfConcurrencyConflict(ex.getErrorCode());
        switch (ex.getErrorCode())
        {
            case 1062: // ER_DUP_ENTRY
                throw ConstraintViolation(
                    "A product with this SKU already exists.");
            case 1451: // ER_ROW_IS_REFERENCED_2
            case 1452: // ER_NO_REFERENCED_ROW_2
                throw ConstraintViolation(
                    "The selected category or supplier does not exist.");
            case 4025: // ER_CONSTRAINT_FAILED (CHECK)
            case 3819: // MySQL equivalent
                throw ConstraintViolation(
                    "A value violates a database constraint "
                    "(price, quantity and reorder level cannot be negative).");
            default:
                throw DatabaseError(std::string("Database error: ") +
                                    ex.what());
        }
    }

    // Runs f(), converting connector exceptions into application exceptions.
    template <class F>
    auto guarded(F&& f) -> decltype(f())
    {
        try
        {
            return f();
        }
        catch (sql::SQLException& ex)
        {
            translate(ex);
        }
    }

    std::string str(const sql::SQLString& s) { return std::string(s.c_str()); }

    void bindOptionalInt(sql::PreparedStatement& ps, int index,
                         const std::optional<int>& value)
    {
        if (value)
            ps.setInt(index, *value);
        else
            ps.setNull(index, sql::Types::INTEGER);
    }

    std::optional<int> readOptionalInt(sql::ResultSet& rs, int index)
    {
        int v = rs.getInt(index);
        if (rs.wasNull())
            return std::nullopt;
        return v;
    }

    Product readProduct(sql::ResultSet& rs)
    {
        Product p;
        p.id = rs.getInt(1);
        p.sku = str(rs.getString(2));
        p.name = str(rs.getString(3));
        p.description = str(rs.getString(4));
        p.categoryId = readOptionalInt(rs, 5);
        p.categoryName = str(rs.getString(6));
        p.supplierId = readOptionalInt(rs, 7);
        p.supplierName = str(rs.getString(8));
        p.supplierActive = p.supplierId ? rs.getBoolean(9) : true;
        p.unitPrice = Money::parse(str(rs.getString(10))).value_or(Money());
        p.quantity = rs.getInt(11);
        p.reorderLevel = rs.getInt(12);
        p.active = rs.getBoolean(13);
        p.createdAt = str(rs.getString(14));
        p.updatedAt = str(rs.getString(15));
        if (readOptionalInt(rs, 16))
        {
            AmmunitionDetails details;
            details.manufacturer = str(rs.getString(17));
            details.caliber = str(rs.getString(18));
            details.productType = str(rs.getString(19));
            details.packagingUnit = str(rs.getString(20));
            details.unitsPerPackage = rs.getInt(21);
            details.supplierReference = str(rs.getString(22));
            details.documentationReference = str(rs.getString(23));
            details.storageLocation = str(rs.getString(24));
            details.regulatoryClassification = str(rs.getString(25));
            p.ammunition = std::move(details);
        }
        return p;
    }
}

ProductRepository::ProductRepository(DatabaseConnection& db) : m_db(db) {}

int ProductRepository::create(const Product& product)
{
    return guarded([&]
    {
        sql::Connection& conn = m_db.get();
        conn.setAutoCommit(false);
        try
        {
            requireActiveSupplier(conn, product.supplierId);

            std::unique_ptr<sql::PreparedStatement> ps(conn.prepareStatement(
                "INSERT INTO products (sku, product_name, description, "
                "category_id, supplier_id, unit_price, quantity, reorder_level, "
                "is_active) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));

            ps->setString(1, product.sku);
            ps->setString(2, product.name);
            ps->setString(3, product.description);
            bindOptionalInt(*ps, 4, product.categoryId);
            bindOptionalInt(*ps, 5, product.supplierId);
            ps->setString(6, product.unitPrice.toString());
            ps->setInt(7, product.quantity);
            ps->setInt(8, product.reorderLevel);
            ps->setBoolean(9, product.active);
            ps->executeUpdate();

            std::unique_ptr<sql::Statement> st(conn.createStatement());
            std::unique_ptr<sql::ResultSet> rs(
                st->executeQuery("SELECT LAST_INSERT_ID()"));
            if (!rs->next())
                throw DatabaseError("Could not read the new product id.");
            const int id = rs->getInt(1);
            saveAmmunitionDetails(conn, id, product.ammunition);
            conn.commit();
            conn.setAutoCommit(true);
            return id;
        }
        catch (...)
        {
            conn.rollback();
            conn.setAutoCommit(true);
            throw;
        }
    });
}

std::vector<Product> ProductRepository::getAll(bool includeInactive)
{
    return guarded([&]
    {
        std::string query = kSelectProduct;
        if (!includeInactive)
            query += "WHERE p.is_active = TRUE ";
        query += "ORDER BY p.product_name, p.product_id";

        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(query));
        std::unique_ptr<sql::ResultSet> rs(ps->executeQuery());

        std::vector<Product> products;
        while (rs->next())
            products.push_back(readProduct(*rs));
        return products;
    });
}

std::optional<Product> ProductRepository::getById(int id)
{
    return guarded([&]() -> std::optional<Product>
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                std::string(kSelectProduct) + "WHERE p.product_id = ?"));
        ps->setInt(1, id);
        std::unique_ptr<sql::ResultSet> rs(ps->executeQuery());
        if (!rs->next())
            return std::nullopt;
        return readProduct(*rs);
    });
}

void ProductRepository::update(const Product& product)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        connection.setAutoCommit(false);
        try
        {
            if (!product.expectedRevision.empty())
            {
                {
                    std::unique_ptr<sql::PreparedStatement> lock(
                        connection.prepareStatement(
                            "SELECT product_id FROM products "
                            "WHERE product_id = ? FOR UPDATE"));
                    lock->setInt(1, product.id);
                    std::unique_ptr<sql::ResultSet> locked(
                        lock->executeQuery());
                    if (!locked->next())
                        throw ConstraintViolation("Product not found.");
                }
                std::unique_ptr<sql::PreparedStatement> current(
                    connection.prepareStatement(
                        std::string(kSelectProduct) + "WHERE p.product_id = ?"));
                current->setInt(1, product.id);
                std::unique_ptr<sql::ResultSet> row(current->executeQuery());
                if (!row->next() ||
                    editRevision(readProduct(*row)) != product.expectedRevision)
                    throw ConstraintViolation(kProductChanged);
            }

            requireActiveSupplier(connection, product.supplierId);

            // is_active is changed only by activate() and deactivate().
            std::unique_ptr<sql::PreparedStatement> ps(
                connection.prepareStatement(
                    "UPDATE products SET sku = ?, product_name = ?, "
                    "description = ?, category_id = ?, supplier_id = ?, "
                    "unit_price = ?, reorder_level = ? "
                    "WHERE product_id = ?"));

            ps->setString(1, product.sku);
            ps->setString(2, product.name);
            ps->setString(3, product.description);
            bindOptionalInt(*ps, 4, product.categoryId);
            bindOptionalInt(*ps, 5, product.supplierId);
            ps->setString(6, product.unitPrice.toString());
            ps->setInt(7, product.reorderLevel);
            ps->setInt(8, product.id);
            ps->executeUpdate();
            saveAmmunitionDetails(connection, product.id, product.ammunition);

            connection.commit();
            connection.setAutoCommit(true);
        }
        catch (...)
        {
            connection.rollback();
            connection.setAutoCommit(true);
            throw;
        }
    });
}

void ProductRepository::deactivate(int id)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                "UPDATE products SET is_active = FALSE WHERE product_id = ?"));
        ps->setInt(1, id);
        ps->executeUpdate();
    });
}

void ProductRepository::activate(int id)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                "UPDATE products SET is_active = TRUE WHERE product_id = ?"));
        ps->setInt(1, id);
        ps->executeUpdate();
    });
}

bool ProductRepository::skuExists(const std::string& sku, int excludeId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                "SELECT 1 FROM products WHERE sku = ? AND product_id <> ? "
                "LIMIT 1"));
        ps->setString(1, sku);
        ps->setInt(2, excludeId);
        std::unique_ptr<sql::ResultSet> rs(ps->executeQuery());
        return rs->next();
    });
}

bool ProductRepository::categoryExists(int categoryId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                "SELECT 1 FROM categories WHERE category_id = ? LIMIT 1"));
        ps->setInt(1, categoryId);
        std::unique_ptr<sql::ResultSet> rs(ps->executeQuery());
        return rs->next();
    });
}

bool ProductRepository::activeSupplierExists(int supplierId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                "SELECT 1 FROM suppliers "
                "WHERE supplier_id = ? AND is_active = TRUE LIMIT 1"));
        ps->setInt(1, supplierId);
        std::unique_ptr<sql::ResultSet> rs(ps->executeQuery());
        return rs->next();
    });
}

std::vector<Category> ProductRepository::getCategories()
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> ps(
            m_db.get().prepareStatement(
                "SELECT category_id, category_name FROM categories "
                "WHERE is_active = TRUE "
                "ORDER BY category_name"));
        std::unique_ptr<sql::ResultSet> rs(ps->executeQuery());

        std::vector<Category> categories;
        while (rs->next())
            categories.push_back({rs->getInt(1), str(rs->getString(2))});
        return categories;
    });
}
