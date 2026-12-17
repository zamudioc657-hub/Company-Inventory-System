-- 029: let the recycle bin hold services, rental equipment and customer equipment.
-- SQLite cannot change a CHECK, so the table is rebuilt: rows are copied first, ids are kept.
CREATE TABLE recycle_bin_new (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    entity     TEXT NOT NULL CHECK (entity IN ('category', 'subcategory', 'supplier', 'product', 'member', 'user', 'service', 'rental_asset', 'customer_equipment')),
    entity_id  INTEGER NOT NULL,
    label      TEXT NOT NULL,
    detail     TEXT NOT NULL DEFAULT '',
    snapshot   TEXT NOT NULL,
    deleted_by INTEGER REFERENCES users(id) ON DELETE SET NULL,
    deleted_at TEXT NOT NULL
);
INSERT INTO recycle_bin_new (id, entity, entity_id, label, detail, snapshot, deleted_by, deleted_at)
    SELECT id, entity, entity_id, label, detail, snapshot, deleted_by, deleted_at FROM recycle_bin;
DROP TABLE recycle_bin;
ALTER TABLE recycle_bin_new RENAME TO recycle_bin;
CREATE INDEX idx_recycle_bin_deleted ON recycle_bin(deleted_at);