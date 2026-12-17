-- 032: sales calendar becomes its own permission (Super Admin only) and a limited roles permission for the Admin.
-- NOT YET RUN on a MySQL/MariaDB server.
INSERT INTO permissions (code, module, description) VALUES
    ('calendar.view', 'Sales', 'View the sales calendar'),
    ('roles.limited', 'Users', 'Turn some Staff permissions on or off (the list is fixed in the program)');
-- the owner's rule: only the Super Admin sees the sales calendar; the Admin (head of staff) may adjust Staff a little
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'calendar.view'
    WHERE r.code = 'super_admin';
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'roles.limited'
    WHERE r.code IN ('admin', 'super_admin');
