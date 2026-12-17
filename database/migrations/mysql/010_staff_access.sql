-- 010: staff see every customer's transactions and can produce the daily report they submit (requested by the owner).
INSERT INTO permissions (code, module, description) VALUES
    ('reports.daily', 'Reports', 'View and download the daily sales report');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'reports.daily'
    WHERE r.code IN ('staff', 'admin', 'super_admin');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'sales.view_all'
    WHERE r.code = 'staff'
      AND NOT EXISTS (SELECT 1 FROM role_permissions x WHERE x.role_id = r.id AND x.permission_id = p.id);
-- NOT YET RUN on a MySQL/MariaDB server.
