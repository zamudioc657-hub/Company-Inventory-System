#include "data/CategoryRepository.h"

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
                "A category with this name already exists.");
        if (error.getErrorCode() == 1451 || error.getErrorCode() == 1452)
            throw ConstraintViolation(
                "The category is still referenced by a product.");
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

    Category readCategory(sql::ResultSet& result)
    {
        Category category;
        category.id = result.getInt(1);
        category.name = str(result.getString(2));
        category.description = str(result.getString(3));
        category.active = result.getBoolean(4);
        category.productCount = result.getInt(5);
        return category;
    }

    constexpr const char* kSelectCategories =
        "SELECT c.category_id, c.category_name, c.description, c.is_active, "
        "COUNT(p.product_id) "
        "FROM categories c "
        "LEFT JOIN products p ON p.category_id = c.category_id ";
}

CategoryRepository::CategoryRepository(DatabaseConnection& db) : m_db(db) {}

int CategoryRepository::create(const Category& category)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "INSERT INTO categories (category_name, description) "
                "VALUES (?, ?)"));
        statement->setString(1, category.name);
        statement->setString(2, category.description);
        statement->executeUpdate();

        std::unique_ptr<sql::Statement> idStatement(
            connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(
            idStatement->executeQuery("SELECT LAST_INSERT_ID()"));
        if (!result->next())
            throw std::runtime_error("Could not read the new category id.");
        return result->getInt(1);
    });
}

std::vector<Category> CategoryRepository::getAll(bool includeInactive)
{
    return guarded([&]
    {
        std::string query = kSelectCategories;
        if (!includeInactive)
            query += "WHERE c.is_active = TRUE ";
        query +=
            "GROUP BY c.category_id, c.category_name, c.description, "
            "c.is_active ORDER BY c.category_name, c.category_id";

        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(query));
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());

        std::vector<Category> categories;
        while (result->next())
            categories.push_back(readCategory(*result));
        return categories;
    });
}

std::optional<Category> CategoryRepository::getById(int id)
{
    return guarded([&]() -> std::optional<Category>
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kSelectCategories) +
                "WHERE c.category_id = ? "
                "GROUP BY c.category_id, c.category_name, c.description, "
                "c.is_active"));
        statement->setInt(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            return std::nullopt;
        return readCategory(*result);
    });
}

void CategoryRepository::update(const Category& category)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE categories SET category_name = ?, description = ? "
                "WHERE category_id = ?"));
        statement->setString(1, category.name);
        statement->setString(2, category.description);
        statement->setInt(3, category.id);
        statement->executeUpdate();
    });
}

void CategoryRepository::deactivate(int id)
{
    guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "UPDATE categories SET is_active = FALSE "
                "WHERE category_id = ?"));
        statement->setInt(1, id);
        statement->executeUpdate();
    });
}

bool CategoryRepository::nameExists(const std::string& name, int excludeId)
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                "SELECT 1 FROM categories "
                "WHERE category_name = ? AND category_id <> ? LIMIT 1"));
        statement->setString(1, name);
        statement->setInt(2, excludeId);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        return result->next();
    });
}
