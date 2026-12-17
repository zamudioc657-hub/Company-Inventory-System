-- 021: recycle bin and category pictures. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE categories ADD COLUMN image VARCHAR(255) NULL;

CREATE TABLE recycle_bin (
    id         INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
    entity     VARCHAR(20) NOT NULL,
    entity_id  INT UNSIGNED NOT NULL,
    label      VARCHAR(255) NOT NULL,
    detail     VARCHAR(255) NOT NULL DEFAULT '',
    snapshot   MEDIUMTEXT NOT NULL,
    deleted_by INT UNSIGNED NULL,
    deleted_at VARCHAR(19) NOT NULL,
    CONSTRAINT chk_recycle_entity CHECK (entity IN ('category', 'subcategory', 'supplier', 'product', 'member', 'user')),
    CONSTRAINT fk_recycle_user FOREIGN KEY (deleted_by) REFERENCES users(id) ON DELETE SET NULL,
    INDEX idx_recycle_bin_deleted (deleted_at)
);

INSERT INTO permissions (code, module, description) VALUES
    ('recycle.manage', 'System', 'See the recycle bin, restore deleted records and delete them for good');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'recycle.manage'
    WHERE r.code IN ('admin', 'super_admin');

