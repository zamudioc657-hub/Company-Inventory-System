-- 021: recycle bin and category pictures. Additive only.
-- A deleted row is copied into recycle_bin (snapshot as JSON) before it is removed, so it can be restored with its old id.
ALTER TABLE categories ADD COLUMN image TEXT;

CREATE TABLE recycle_bin (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    entity     TEXT NOT NULL CHECK (entity IN ('category', 'subcategory', 'supplier', 'product', 'member', 'user')),
    entity_id  INTEGER NOT NULL,
    label      TEXT NOT NULL,
    detail     TEXT NOT NULL DEFAULT '',
    snapshot   TEXT NOT NULL,
    deleted_by INTEGER REFERENCES users(id) ON DELETE SET NULL,
    deleted_at TEXT NOT NULL
);
CREATE INDEX idx_recycle_bin_deleted ON recycle_bin(deleted_at);

INSERT INTO permissions (code, module, description) VALUES
    ('recycle.manage', 'System', 'See the recycle bin, restore deleted records and delete them for good');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'recycle.manage'
    WHERE r.code IN ('admin', 'super_admin');
