#include "SqliteDatabase.h"

#include <sqlite3.h>

#include <filesystem>

namespace {

class Statement {
public:
    Statement(sqlite3* db, const std::string& sql) : db_(db) {
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK)
            throw DbError(std::string("SQL prepare failed: ") + sqlite3_errmsg(db));
    }
    ~Statement() { if (stmt_) sqlite3_finalize(stmt_); }
    sqlite3_stmt* get() const { return stmt_; }

    void bind(const Params& params) {
        for (size_t i = 0; i < params.size(); ++i) {
            int idx = static_cast<int>(i) + 1;
            const DbValue& v = params[i];
            int rc = SQLITE_OK;
            switch (v.kind()) {
                case DbValue::Kind::Null: rc = sqlite3_bind_null(stmt_, idx); break;
                case DbValue::Kind::Int: rc = sqlite3_bind_int64(stmt_, idx, v.asInt()); break;
                case DbValue::Kind::Real: rc = sqlite3_bind_double(stmt_, idx, v.asReal()); break;
                case DbValue::Kind::Text:
                    rc = sqlite3_bind_text(stmt_, idx, v.asText().c_str(), static_cast<int>(v.asText().size()),
                                           SQLITE_TRANSIENT);
                    break;
            }
            if (rc != SQLITE_OK) throw DbError(std::string("SQL bind failed: ") + sqlite3_errmsg(db_));
        }
    }

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

}  // namespace

SqliteDatabase::SqliteDatabase(const std::string& path) : path_(path) {
    std::error_code ec;
    std::filesystem::path p = std::filesystem::u8path(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);

    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        std::string msg = db_ ? sqlite3_errmsg(db_) : "out of memory";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw DbError("Cannot open SQLite database '" + path + "': " + msg);
    }
    sqlite3_busy_timeout(db_, 5000);
    execute("PRAGMA foreign_keys = ON");
}

SqliteDatabase::~SqliteDatabase() {
    if (db_) sqlite3_close(db_);
}

std::vector<Row> SqliteDatabase::query(const std::string& sql, const Params& params) {
    Statement st(db_, sql);
    st.bind(params);

    std::vector<Row> rows;
    int cols = sqlite3_column_count(st.get());
    while (true) {
        int rc = sqlite3_step(st.get());
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) throw DbError(std::string("SQL error: ") + sqlite3_errmsg(db_));
        Row row;
        for (int c = 0; c < cols; ++c) {
            const char* name = sqlite3_column_name(st.get(), c);
            bool isNull = sqlite3_column_type(st.get(), c) == SQLITE_NULL;
            const unsigned char* text = sqlite3_column_text(st.get(), c);
            row.set(name, text ? reinterpret_cast<const char*>(text) : "", isNull);
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

long long SqliteDatabase::execute(const std::string& sql, const Params& params) {
    Statement st(db_, sql);
    st.bind(params);
    int rc = sqlite3_step(st.get());
    // the constraint messages are useful to the log, the API hides them from users
    if (rc != SQLITE_DONE && rc != SQLITE_ROW) throw DbError(std::string("SQL error: ") + sqlite3_errmsg(db_));
    return sqlite3_changes(db_);
}

long long SqliteDatabase::lastInsertId() { return sqlite3_last_insert_rowid(db_); }

void SqliteDatabase::begin() { execute("BEGIN"); }
void SqliteDatabase::commit() { execute("COMMIT"); }
void SqliteDatabase::rollback() { execute("ROLLBACK"); }
