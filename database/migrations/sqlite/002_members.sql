-- 002: members, the optional member link on sales, and the members.* permissions.
-- Additive only: existing sales keep member_id = NULL.

CREATE TABLE members (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    member_no  TEXT NOT NULL UNIQUE,
    full_name  TEXT NOT NULL,
    phone      TEXT,
    email      TEXT,
    photo      TEXT,
    notes      TEXT,
    status     TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'inactive')),
    created_at TEXT NOT NULL,
    updated_at TEXT NOT NULL
);
CREATE INDEX idx_members_name ON members(full_name);

ALTER TABLE sales ADD COLUMN member_id INTEGER REFERENCES members(id);
CREATE INDEX idx_sales_member ON sales(member_id);

INSERT INTO permissions (code, module, description) VALUES
    ('members.view',   'Members', 'View the members list and profiles'),
    ('members.manage', 'Members', 'Add, edit and deactivate members, change profile pictures');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'members.view'
    WHERE r.code IN ('staff', 'admin', 'super_admin');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'members.manage'
    WHERE r.code IN ('admin', 'super_admin');
