#include "MySqlDatabase.h"
#ifdef EPFR_WITH_MYSQL
#include <mysql.h>

namespace {
using Statement = std::unique_ptr<MYSQL_STMT, decltype(&mysql_stmt_close)>;

Statement run(MYSQL* connection, const std::string& sql, const Params& params) {
    Statement st(mysql_stmt_init(connection), mysql_stmt_close);
    if (!st) throw DbError("Cannot allocate statement");
    auto p = st.get();
    if (mysql_stmt_prepare(p, sql.data(), sql.size())) throw DbError(mysql_stmt_error(p));
    if (mysql_stmt_param_count(p) != params.size()) throw DbError("Parameter count mismatch");
    std::vector<MYSQL_BIND> binds(params.size());
    std::vector<long long> ints(params.size());
    std::vector<double> numbers(params.size());
    for (size_t i = 0; i < params.size(); ++i) {
        auto& b = binds[i];
        auto& v = params[i];
        switch (v.kind()) {
            case DbValue::Kind::Null: b.buffer_type = MYSQL_TYPE_NULL; break;
            case DbValue::Kind::Int:
                ints[i] = v.asInt(); b.buffer_type = MYSQL_TYPE_LONGLONG; b.buffer = &ints[i]; break;
            case DbValue::Kind::Real:
                numbers[i] = v.asReal(); b.buffer_type = MYSQL_TYPE_DOUBLE; b.buffer = &numbers[i]; break;
            case DbValue::Kind::Text:
                b.buffer_type = MYSQL_TYPE_STRING;
                b.buffer = const_cast<char*>(v.asText().data());
                b.buffer_length = v.asText().size();
                break;
        }
    }
    if ((!binds.empty() && mysql_stmt_bind_param(p, binds.data())) || mysql_stmt_execute(p))
        throw DbError(mysql_stmt_error(p));
    return st;
}
}

MySqlDatabase::MySqlDatabase(const DatabaseConfig& cfg) : cfg_(cfg) {
    std::unique_ptr<MYSQL, decltype(&mysql_close)> handle(mysql_init(nullptr), mysql_close);
    if (!handle || mysql_options(handle.get(), MYSQL_SET_CHARSET_NAME, "utf8mb4") ||
        !mysql_real_connect(handle.get(), cfg.host.c_str(), cfg.user.c_str(), cfg.password.c_str(),
                            cfg.name.c_str(), cfg.port, nullptr, 0))
        throw DbError(handle ? mysql_error(handle.get()) : "Cannot initialize MariaDB");
    conn_ = handle.release();
}
MySqlDatabase::~MySqlDatabase() { mysql_close(conn_); }
std::string MySqlDatabase::description() const { return "MariaDB " + cfg_.host + "/" + cfg_.name; }

std::vector<Row> MySqlDatabase::query(const std::string& sql, const Params& params) {
    auto st = run(conn_, sql, params);
    auto p = st.get();
    std::unique_ptr<MYSQL_RES, decltype(&mysql_free_result)> meta(mysql_stmt_result_metadata(p), mysql_free_result);
    if (!meta) throw DbError("Missing result metadata");
    auto fields = mysql_fetch_fields(meta.get());
    unsigned n = mysql_num_fields(meta.get());
    std::vector<MYSQL_BIND> binds(n);
    std::vector<unsigned long> lengths(n);
    std::vector<my_bool> nulls(n);
    for (unsigned i = 0; i < n; ++i) {
        binds[i].buffer_type = MYSQL_TYPE_STRING;
        binds[i].length = &lengths[i];
        binds[i].is_null = &nulls[i];
    }
    if (mysql_stmt_bind_result(p, binds.data())) throw DbError(mysql_stmt_error(p));
    std::vector<Row> rows;
    // Probe lengths first so large text fields are neither truncated nor preallocated per row.
    for (;;) {
        int rc = mysql_stmt_fetch(p);
        if (rc == MYSQL_NO_DATA) break;
        if (rc && rc != MYSQL_DATA_TRUNCATED) throw DbError(mysql_stmt_error(p));
        Row row;
        for (unsigned i = 0; i < n; ++i) {
            std::string value(nulls[i] ? 0 : lengths[i], '\0');
            if (!value.empty()) {
                MYSQL_BIND column{};
                column.buffer_type = MYSQL_TYPE_STRING;
                column.buffer = value.data();
                column.buffer_length = value.size();
                if (mysql_stmt_fetch_column(p, &column, i, 0)) throw DbError(mysql_stmt_error(p));
            }
            row.set(fields[i].name, value, nulls[i]);
        }
        rows.push_back(std::move(row));
    }
    return rows;
}
long long MySqlDatabase::execute(const std::string& sql, const Params& params) {
    auto st = run(conn_, sql, params);
    return mysql_stmt_affected_rows(st.get());
}
long long MySqlDatabase::lastInsertId() { return query("SELECT LAST_INSERT_ID() AS v").at(0).i64("v"); }
void MySqlDatabase::begin() { execute("START TRANSACTION"); }
void MySqlDatabase::commit() { if (mysql_commit(conn_)) throw DbError(mysql_error(conn_)); }
void MySqlDatabase::rollback() { if (mysql_rollback(conn_)) throw DbError(mysql_error(conn_)); }
#endif
