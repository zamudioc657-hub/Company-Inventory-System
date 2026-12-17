CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

INSERT IGNORE INTO roles (role_name) VALUES
    ('super_admin'),
    ('admin'),
    ('staff');

INSERT IGNORE INTO permissions (permission_name) VALUES
    ('dashboard.view'),
    ('products.view'),
    ('products.create'),
    ('products.edit'),
    ('products.deactivate'),
    ('categories.view'),
    ('categories.create'),
    ('categories.edit'),
    ('categories.deactivate'),
    ('suppliers.view'),
    ('suppliers.create'),
    ('suppliers.edit'),
    ('suppliers.deactivate'),
    ('inventory.view'),
    ('inventory.manage'),
    ('reports.view'),
    ('users.manage'),
    ('roles.manage'),
    ('system.configure'),
    ('system.configure.limited');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r CROSS JOIN permissions p
WHERE r.role_name = 'super_admin';

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'dashboard.view',
    'products.view',
    'products.create',
    'products.edit',
    'products.deactivate',
    'categories.view',
    'categories.create',
    'categories.edit',
    'categories.deactivate',
    'suppliers.view',
    'suppliers.create',
    'suppliers.edit',
    'suppliers.deactivate',
    'inventory.view',
    'inventory.manage',
    'reports.view',
    'users.manage',
    'system.configure.limited'
)
WHERE r.role_name = 'admin';

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'dashboard.view',
    'products.view',
    'categories.view',
    'suppliers.view',
    'inventory.view',
    'inventory.manage'
)
WHERE r.role_name = 'staff';

-- Preserve existing account access while moving the old role names to the
-- three-role model. Legacy administrator accounts retain Super Admin access.
INSERT IGNORE INTO user_roles (user_id, role_id)
SELECT ur.user_id, replacement.role_id
FROM user_roles ur
JOIN roles legacy ON legacy.role_id = ur.role_id
JOIN roles replacement
  ON replacement.role_name = CASE legacy.role_name
      WHEN 'administrator' THEN 'super_admin'
      WHEN 'operator' THEN 'staff'
  END
WHERE legacy.role_name IN ('administrator', 'operator');

DELETE ur
FROM user_roles ur
JOIN roles legacy ON legacy.role_id = ur.role_id
WHERE legacy.role_name IN ('administrator', 'operator');

DELETE rp
FROM role_permissions rp
JOIN roles legacy ON legacy.role_id = rp.role_id
WHERE legacy.role_name IN ('administrator', 'operator');

DELETE legacy
FROM roles legacy
WHERE legacy.role_name IN ('administrator', 'operator');

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('004', 'roles_permissions');
