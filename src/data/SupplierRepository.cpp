#include "data/SupplierRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>

#include "data/DatabaseConnection.h"
#include "data/RepositoryErrors.h"

namespace
{
    [[noreturn]] void translate(sql::SQLException& error)
    {
        if (error.getErrorCode() == 1062)
            throw ConstraintViolation(
                "A supplier with this name already exists.");
        if (error.getErrorCode() == 1451 || error.getErrorCode() == 1452)
            throw ConstraintViolation(
                "The supplier is still referenced by a product.");
        throw std::runtime_error(std::string("Database error: ") +
                                 error.what());
    }

    template <class F>
    auto guarded(F&& operation) -> decltype(operation())
    {
        try
        {
            return operation();
        }
        catch (sql::SQLException& error)
        {
            translate(error);
        }
    }

    std::string str(const sql::SQLString& value)
    {
        return std::string(value.c_str());
    }

    Supplier readSupplier(sql::ResultSet& result)
    {
        Supplier supplier;
        supplier.id = result.getInt(1);
        supplier.name = str(result.getString(2));
        supplier.contactName = str(result.getString(3));
        supplier.email = str(result.getString(4));
        supplier.phone = str(result.getString(5));
        supplier.address = str(result.getString(6));
        supplier.active = result.getBoolean(7);
        return supplier;
    }

    constexpr const char* kSelectSupplier =
        "SELECT supplier_id, supplier_name, contact_name, email, phone, "
        "address, is_active FROM suppliers ";
}

SupplierRepository::SupplierRepository(DatabaseConnection& db) : m_db(db) {}

int SupplierRepository::create(const Supplier& supplier)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "INSERT INTO suppliers (supplier_name, contact_name, email, "
                "phone, address) VALUES (?, ?, ?, ?, ?)"));
        statement->setString(1, supplier.name);
        statement->setString(2, supplier.contactName);
        statement->setString(3, supplier.email);
        statement->setString(4, supplier.phone);
        statement->setString(5, supplier.address);
        statement->executeUpdate();

        std::unique_ptr<sql::Statement> idStatement(
            connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(
            idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
        if (!result->next())
            throw std::runtime_error("Could not read the new supplier id.");
        return result->getInt(1);
    });
}

std::vector<Supplier> SupplierRepository::getAll(bool includeInactive)
{
    return guarded([&]
    {
        std::string query = kSelectSupplier;
        if (!includeInactive)
            query += "WHERE is_active = TRUE ";
        query += "ORDER BY supplier_name, supplier_id";

        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(query));
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<Supplier> suppliers;
        while (result->next())
            suppliers.push_back(readSupplier(*result));
        return suppliers;
    });
}

std::optional<Supplier> SupplierRepository::getById(int id)
{
    return guarded([&]() -> std::optional<Supplier>
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kSelectSupplier) + "WHERE supplier_id = ?"));
        statement->setInt(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            return std::nullopt;
        return readSupplier(*result);
    });
}

void SupplierRepository::update(const Supplier& supplier)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE suppliers SET supplier_name = ?, contact_name = ?, "
                "email = ?, phone = ?, address = ? WHERE supplier_id = ?"));
        statement->setString(1, supplier.name);
        statement->setString(2, supplier.contactName);
        statement->setString(3, supplier.email);
        statement->setString(4, supplier.phone);
        statement->setString(5, supplier.address);
        statement->setInt(6, supplier.id);
        statement->executeUpdate();
    });
}

void SupplierRepository::deactivate(int id)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE suppliers SET is_active = FALSE "
                "WHERE supplier_id = ?"));
        statement->setInt(1, id);
        statement->executeUpdate();
    });
}

bool SupplierRepository::nameExists(const std::string& name, int excludeId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT 1 FROM suppliers "
                "WHERE supplier_name = ? AND supplier_id <> ? LIMIT 1"));
        statement->setString(1, name);
        statement->setInt(2, excludeId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        return result->next();
    });
}
