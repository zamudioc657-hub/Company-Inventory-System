CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

INSERT IGNORE INTO permissions (permission_name) VALUES
    ('system.config.view'),
    ('system.config.manage');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'system.config.view'
WHERE r.role_name IN ('super_admin', 'admin', 'staff');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'system.config.manage'
WHERE r.role_name IN ('super_admin', 'admin');

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('007', 'general_system_settings');
