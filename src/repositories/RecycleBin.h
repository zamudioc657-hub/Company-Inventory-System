#pragma once

#include <string>
#include <vector>

#include "../db/Database.h"

struct RecycleEntry {
    long long id = 0;
    std::string entity;  // category, subcategory, supplier, product, member, user
    long long entityId = 0;
    std::string label, detail, deletedBy, deletedAt;
};

// The recycle bin. Before a record is deleted, keep() copies it (and the rows that go with it) into
// recycle_bin as JSON; restore() puts it back with its old id. Nothing else in the system reads these copies,
// and the copy never leaves the server (the list below shows only label and dates).
class RecycleBin {
public:
    explicit RecycleBin(Database& db) : db_(db) {}

    // Call inside the same transaction as the delete, before the delete.
    void keep(const std::string& entity, long long id, long long actorId);

    std::vector<RecycleEntry> list();
    RecycleEntry get(long long binId);
    // Throws a conflict when the record can no longer be put back (its category is gone, the name is taken again...).
    void restore(long long binId);
    void purge(long long binId);  // forever

    // The permission needed to restore or purge this kind of record.
    static std::string permissionFor(const std::string& entity);

private:
    Database& db_;
};
