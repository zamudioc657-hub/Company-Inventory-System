CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

INSERT IGNORE INTO permissions (permission_name) VALUES
    ('system.health.view'),
    ('backup.manage'),
    ('backup.restore');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'system.health.view',
    'backup.manage'
)
WHERE r.role_name IN ('super_admin', 'admin');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'backup.restore'
WHERE r.role_name = 'super_admin';

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('006', 'system_administration_permissions');
