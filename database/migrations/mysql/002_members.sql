-- 002: members, the optional member link on sales, and the members.* permissions.
-- Additive only: existing sales keep member_id = NULL.
-- NOT YET RUN on a MySQL/MariaDB server.

CREATE TABLE members (
    id         INT UNSIGNED NOT NULL AUTO_INCREMENT,
    member_no  VARCHAR(20)  NOT NULL,
    full_name  VARCHAR(120) NOT NULL,
    phone      VARCHAR(40)  NULL,
    email      VARCHAR(120) NULL,
    photo      VARCHAR(255) NULL,
    notes      VARCHAR(500) NULL,
    status     VARCHAR(10)  NOT NULL DEFAULT 'active',
    created_at DATETIME NOT NULL,
    updated_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_members_no (member_no),
    KEY idx_members_name (full_name),
    CONSTRAINT chk_members_status CHECK (status IN ('active', 'inactive'))
) ENGINE=InnoDB;

ALTER TABLE sales
    ADD COLUMN member_id INT UNSIGNED NULL,
    ADD KEY idx_sales_member (member_id),
    ADD CONSTRAINT fk_sales_member FOREIGN KEY (member_id) REFERENCES members(id);

INSERT INTO permissions (code, module, description) VALUES
    ('members.view',   'Members', 'View the members list and profiles'),
    ('members.manage', 'Members', 'Add, edit and deactivate members, change profile pictures');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'members.view'
    WHERE r.code IN ('staff', 'admin', 'super_admin');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'members.manage'
    WHERE r.code IN ('admin', 'super_admin');
