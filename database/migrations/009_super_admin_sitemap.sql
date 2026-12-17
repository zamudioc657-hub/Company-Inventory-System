CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

ALTER TABLE users
    ADD COLUMN IF NOT EXISTS email VARCHAR(254) NULL AFTER full_name;

INSERT IGNORE INTO permissions (permission_name) VALUES
    ('account.profile.manage'),
    ('account.password.change');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'account.profile.manage',
    'account.password.change'
)
WHERE r.role_name IN ('super_admin', 'admin', 'staff');

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('009', 'super_admin_sitemap');
