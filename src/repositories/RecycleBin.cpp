#include "RecycleBin.h"

#include <cctype>

#include "../core/Errors.h"
#include "../core/Json.h"
#include "../core/Util.h"

namespace {

struct Parent {
    const char* column;
    const char* table;
    bool optional;  // an optional link is cleared when the parent is gone, a required one blocks the restore
};

struct Child {
    const char* table;
    const char* column;
};

// What each kind of record is made of. Table and column names come from this list only, never from a request.
struct Kind {
    const char* entity;
    const char* table;
    const char* labelColumn;
    const char* detailColumn;  // "" = none
    const char* permission;
    std::vector<Parent> parents;
    std::vector<Child> children;
};

const std::vector<Kind>& kinds() {
    static const std::vector<Kind> all = {
        {"category", "categories", "name", "inventory_type", "categories.manage", {}, {}},
        {"subcategory", "subcategories", "name", "", "categories.manage", {{"category_id", "categories", false}}, {}},
        {"supplier", "suppliers", "name", "contact_person", "suppliers.manage", {}, {}},
        {"product", "products", "name", "sku", "inventory.manage",
         {{"category_id", "categories", false}, {"subcategory_id", "subcategories", true}, {"supplier_id", "suppliers", true}},
         {{"inventory_movements", "product_id"}}},
        {"member", "members", "full_name", "member_no", "members.manage", {}, {{"member_equipment", "member_id"}}},
        {"user", "users", "full_name", "username", "users.manage", {{"role_id", "roles", false}}, {}},
        {"service", "services", "name", "", "inventory.manage", {}, {}},
        {"rental_asset", "rental_assets", "name", "asset_code", "inventory.manage", {}, {}},
        {"customer_equipment", "member_equipment", "description", "serial_no", "members.manage", {{"member_id", "members", false}}, {}},
    };
    return all;
}

const Kind& kindOf(const std::string& entity) {
    for (const auto& k : kinds())
        if (entity == k.entity) return k;
    throw badRequest("Unknown kind of record.");
}

Json rowToJson(const Row& r) {
    Json j = Json::object();
    for (const auto& c : r.columns()) {
        if (r.isNull(c)) j[c] = nullptr;
        else j[c] = r.str(c);
    }
    return j;
}

bool simpleName(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    return true;
}

// INSERT of one saved row. The column names are checked even though they came out of our own table.
void insertRow(Database& db, const std::string& table, const Json& row) {
    std::string cols, marks;
    Params values;
    for (const auto& m : row.members()) {
        if (!simpleName(m.first)) throw conflict("This saved record is damaged and cannot be restored.");
        cols += (cols.empty() ? "" : ", ") + m.first;
        marks += marks.empty() ? "?" : ", ?";
        if (m.second.isNull()) values.push_back(nullptr);
        else values.push_back(m.second.str());
    }
    db.execute("INSERT INTO " + table + " (" + cols + ") VALUES (" + marks + ")", values);
}

}  // namespace

std::string RecycleBin::permissionFor(const std::string& entity) { return kindOf(entity).permission; }

void RecycleBin::keep(const std::string& entity, long long id, long long actorId) {
    const Kind& k = kindOf(entity);
    auto row = db_.queryOne(std::string("SELECT * FROM ") + k.table + " WHERE id = ?", {id});
    if (!row) return;  // nothing to keep, the delete itself will report it

    Json snapshot = Json::object();
    snapshot["row"] = rowToJson(*row);
    Json children = Json::object();
    for (const auto& c : k.children) {
        Json rows = Json::array();
        for (const auto& r : db_.query(std::string("SELECT * FROM ") + c.table + " WHERE " + c.column + " = ?", {id}))
            rows.push(rowToJson(r));
        children[c.table] = rows;
    }
    snapshot["children"] = children;

    std::string detail = k.detailColumn[0] ? row->str(k.detailColumn) : "";
    db_.execute(
        "INSERT INTO recycle_bin (entity, entity_id, label, detail, snapshot, deleted_by, deleted_at) VALUES (?, ?, ?, ?, ?, ?, ?)",
        {entity, id, row->str(k.labelColumn), detail, snapshot.dump(), actorId > 0 ? DbValue(actorId) : DbValue(), util::nowTimestamp()});
}

namespace {

RecycleEntry entryFrom(const Row& r) {
    RecycleEntry e;
    e.id = r.i64("id");
    e.entity = r.str("entity");
    e.entityId = r.i64("entity_id");
    e.label = r.str("label");
    e.detail = r.str("detail");
    e.deletedBy = r.str("deleted_by_name");
    e.deletedAt = r.str("deleted_at");
    return e;
}

const char* kEntrySelect =
    "SELECT b.id, b.entity, b.entity_id, b.label, b.detail, b.deleted_at, u.full_name AS deleted_by_name "
    "FROM recycle_bin b LEFT JOIN users u ON u.id = b.deleted_by ";

}  // namespace

std::vector<RecycleEntry> RecycleBin::list() {
    std::vector<RecycleEntry> out;
    for (const auto& r : db_.query(std::string(kEntrySelect) + "ORDER BY b.deleted_at DESC, b.id DESC")) out.push_back(entryFrom(r));
    return out;
}

RecycleEntry RecycleBin::get(long long binId) {
    auto rows = db_.query(std::string(kEntrySelect) + "WHERE b.id = ?", {binId});
    if (rows.empty()) throw notFound("That item is no longer in the recycle bin.");
    return entryFrom(rows.front());
}

void RecycleBin::restore(long long binId) {
    RecycleEntry entry = get(binId);
    const Kind& k = kindOf(entry.entity);
    auto stored = db_.queryOne("SELECT snapshot FROM recycle_bin WHERE id = ?", {binId});
    Json snapshot = Json::parse(stored->str("snapshot"));
    Json row = snapshot.at("row");

    DbTransaction tx(db_);
    if (db_.scalarInt(std::string("SELECT COUNT(*) AS v FROM ") + k.table + " WHERE id = ?", {entry.entityId}) > 0)
        throw conflict("A record with this ID already exists, so this one cannot be restored.");

    for (const auto& p : k.parents) {
        if (row.at(p.column).isNull()) continue;
        long long parentId = row.at(p.column).integer();
        bool there = db_.scalarInt(std::string("SELECT COUNT(*) AS v FROM ") + p.table + " WHERE id = ?", {parentId}) > 0;
        if (there) continue;
        if (!p.optional)
            throw conflict(std::string("Restore the ") + p.table + " it belongs to first (it is in the recycle bin or was deleted for good).");
        row[p.column] = nullptr;
    }

    try {
        insertRow(db_, k.table, row);
        for (const auto& c : k.children)
            for (const auto& child : snapshot.at("children").at(c.table).items()) insertRow(db_, c.table, child);
    } catch (const DbError&) {
        throw conflict("This cannot be restored because another record now uses the same name or code. Rename or remove that one first.");
    }
    db_.execute("DELETE FROM recycle_bin WHERE id = ?", {binId});
    tx.commit();
}

void RecycleBin::purge(long long binId) {
    get(binId);
    db_.execute("DELETE FROM recycle_bin WHERE id = ?", {binId});
}
