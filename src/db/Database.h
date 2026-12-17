#pragma once

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

class DbError : public std::runtime_error {
public:
    explicit DbError(const std::string& m) : std::runtime_error(m) {}
};

// A bound parameter. Everything goes through prepared statements.
class DbValue {
public:
    enum class Kind { Null, Int, Real, Text };

    DbValue() = default;
    DbValue(std::nullptr_t) {}
    DbValue(int v) : kind_(Kind::Int), i_(v) {}
    DbValue(long long v) : kind_(Kind::Int), i_(v) {}
    DbValue(double v) : kind_(Kind::Real), d_(v) {}
    DbValue(const char* v) : kind_(Kind::Text), s_(v) {}
    DbValue(std::string v) : kind_(Kind::Text), s_(std::move(v)) {}

    Kind kind() const { return kind_; }
    long long asInt() const { return i_; }
    double asReal() const { return d_; }
    const std::string& asText() const { return s_; }

private:
    Kind kind_ = Kind::Null;
    long long i_ = 0;
    double d_ = 0;
    std::string s_;
};

using Params = std::vector<DbValue>;

class Row {
public:
    void set(const std::string& column, const std::string& value, bool isNull);
    bool has(const std::string& column) const;
    bool isNull(const std::string& column) const;
    const std::string& str(const std::string& column) const;
    long long i64(const std::string& column) const;
    double dbl(const std::string& column) const;
    long long cents(const std::string& column) const;  // decimal column -> cents
    std::vector<std::string> columns() const;

private:
    struct Cell { std::string value; bool null = true; };
    std::map<std::string, Cell> cells_;
};

class Database {
public:
    virtual ~Database() = default;

    virtual std::string driverName() const = 0;
    virtual std::string description() const = 0;

    virtual std::vector<Row> query(const std::string& sql, const Params& params = {}) = 0;
    // returns the number of affected rows
    virtual long long execute(const std::string& sql, const Params& params = {}) = 0;
    virtual long long lastInsertId() = 0;

    virtual void begin() = 0;
    virtual void commit() = 0;
    virtual void rollback() = 0;

    // Convenience helpers built on query()
    std::unique_ptr<Row> queryOne(const std::string& sql, const Params& params = {});
    long long scalarInt(const std::string& sql, const Params& params = {});
    double scalarDouble(const std::string& sql, const Params& params = {});

private:
    friend class DbTransaction;
    bool transactionActive_ = false;
    bool rollbackOnly_ = false;
};

// Rolls back automatically unless commit() was called.
class DbTransaction {
public:
    // Repository transactions join an enclosing request transaction. Only
    // its owner can commit, and an abandoned inner scope poisons the unit.
    explicit DbTransaction(Database& db) : db_(db), owner_(!db.transactionActive_) {
        if (owner_) {
            db_.begin();
            db_.transactionActive_ = true;
            db_.rollbackOnly_ = false;
        }
    }
    ~DbTransaction() {
        if (done_) return;
        db_.rollbackOnly_ = true;
        if (owner_) {
            try { db_.rollback(); } catch (...) {}
            db_.transactionActive_ = false;
        }
    }
    void commit() {
        if (done_ || db_.rollbackOnly_) throw DbError("Transaction cannot commit.");
        if (owner_) {
            db_.commit();
            db_.transactionActive_ = false;
        }
        done_ = true;
    }

    DbTransaction(const DbTransaction&) = delete;
    DbTransaction& operator=(const DbTransaction&) = delete;

private:
    Database& db_;
    bool owner_;
    bool done_ = false;
};
