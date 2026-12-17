CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

INSERT IGNORE INTO permissions (permission_name) VALUES
    ('audit.view'),
    ('backup.manage'),
    ('backup.restore'),
    ('system.health.view'),
    ('system.config.view'),
    ('system.config.manage');

-- Super Admin retains all current permissions; establish explicit grants for
-- actions that are restricted to this role.
INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'roles.manage',
    'system.health.view',
    'backup.manage',
    'backup.restore',
    'system.config.view',
    'system.config.manage'
)
WHERE r.role_name = 'super_admin';

-- Admin manages business records and users, but not roles, backups, or health.
INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'users.manage',
    'audit.view',
    'reports.view',
    'system.config.view',
    'system.config.manage'
)
WHERE r.role_name = 'admin';

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('008', 'role_permission_alignment');

-- Staff may use the inventory dashboard and read operational records, but
-- cannot manage business records or change settings. The read-only settings
-- grant is needed to display the company name throughout the application.
INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'dashboard.view',
    'products.view',
    'categories.view',
    'suppliers.view',
    'inventory.view',
    'inventory.manage',
    'system.config.view'
)
WHERE r.role_name = 'staff';

DELETE rp
FROM role_permissions rp
JOIN roles r ON r.role_id = rp.role_id
JOIN permissions p ON p.permission_id = rp.permission_id
WHERE
    (r.role_name IN ('admin', 'staff') AND p.permission_name IN (
        'roles.manage',
        'system.health.view',
        'backup.manage',
        'backup.restore'
    ))
    OR (r.role_name = 'staff' AND p.permission_name IN (
        'users.manage',
        'audit.view',
        'reports.view',
        'system.config.manage',
        'products.create',
        'products.edit',
        'products.deactivate',
        'categories.create',
        'categories.edit',
        'categories.deactivate',
        'suppliers.create',
        'suppliers.edit',
        'suppliers.deactivate'
    ))
    OR (r.role_name = 'admin' AND p.permission_name IN (
        'roles.manage'
    ));

-- Admins receive limited audit access (the backend caps their query at 100).
-- Restore the explicit grants after removing disallowed assignments above.
INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'users.manage',
    'audit.view',
    'reports.view',
    'system.config.view',
    'system.config.manage'
)
WHERE r.role_name = 'admin';
