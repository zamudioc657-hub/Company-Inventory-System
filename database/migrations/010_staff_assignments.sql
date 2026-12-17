-- 010_staff_assignments.sql
-- Staff / Operator workflow: record assignments, staff-scoped permissions.
--
-- A "record" is a product. An assignment hands one product to one Staff user
-- as a unit of work (a stock count or a record review). Staff never change
-- stock directly: completing a STOCK_COUNT assignment makes the backend post
-- an ADJUSTMENT stock movement and close the assignment in one transaction.
--
-- Safe to re-run: every statement is guarded.

CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS record_assignments (
    assignment_id    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    product_id       INT UNSIGNED    NOT NULL,
    assigned_to      INT UNSIGNED    NOT NULL,
    assigned_by      INT UNSIGNED    NOT NULL,
    assignment_type  ENUM('STOCK_COUNT', 'REVIEW')
                                     NOT NULL DEFAULT 'STOCK_COUNT',
    assignment_status ENUM('PENDING', 'IN_PROGRESS', 'COMPLETED', 'CANCELLED')
                                     NOT NULL DEFAULT 'PENDING',
    -- Snapshot of the system quantity when the count was assigned.
    expected_quantity INT            NULL,
    -- Filled in on completion of a STOCK_COUNT.
    actual_quantity   INT            NULL,
    -- actual_quantity minus the system quantity at completion time.
    variance          INT            NULL,
    -- The ADJUSTMENT movement posted by completion (NULL when no change).
    movement_id       BIGINT UNSIGNED NULL,
    assigned_at       TIMESTAMP      NOT NULL DEFAULT CURRENT_TIMESTAMP,
    due_date          DATE           NULL,
    started_at        TIMESTAMP      NULL,
    completed_at      TIMESTAMP      NULL,
    notes             TEXT           NULL,
    completion_notes  VARCHAR(500)   NULL,

    PRIMARY KEY (assignment_id),
    KEY idx_assignments_user_status (assigned_to, assignment_status, assigned_at),
    KEY idx_assignments_user_date (assigned_to, assigned_at),
    KEY idx_assignments_product (product_id),
    KEY idx_assignments_assigner (assigned_by),
    KEY idx_assignments_movement (movement_id),

    CONSTRAINT chk_assignments_expected CHECK
        (expected_quantity IS NULL OR expected_quantity >= 0),
    CONSTRAINT chk_assignments_actual CHECK
        (actual_quantity IS NULL OR actual_quantity >= 0),

    -- RESTRICT: assignment history must survive; deactivate users/products.
    CONSTRAINT fk_assignments_product
        FOREIGN KEY (product_id) REFERENCES products (product_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_assignments_assigned_to
        FOREIGN KEY (assigned_to) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_assignments_assigned_by
        FOREIGN KEY (assigned_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_assignments_movement
        FOREIGN KEY (movement_id) REFERENCES stock_movements (movement_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO permissions (permission_name) VALUES
    ('assignments.manage'),
    ('staff.dashboard.view'),
    ('staff.assignments.view'),
    ('staff.assignments.complete'),
    ('staff.records.search'),
    ('staff.reports.view');

-- Admin and Super Admin create and cancel assignments.
INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'assignments.manage'
WHERE r.role_name IN ('super_admin', 'admin');

-- Staff get only the staff-scoped permissions (plus the existing read-only
-- settings and own-account grants).
INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name IN (
    'staff.dashboard.view',
    'staff.assignments.view',
    'staff.assignments.complete',
    'staff.records.search',
    'staff.reports.view'
)
WHERE r.role_name = 'staff';

-- Staff no longer read company-wide records or write stock directly. Their
-- views of products and movements are the assignment-scoped staff actions.
DELETE rp
FROM role_permissions rp
JOIN roles r ON r.role_id = rp.role_id
JOIN permissions p ON p.permission_id = rp.permission_id
WHERE r.role_name = 'staff'
  AND p.permission_name IN (
      'dashboard.view',
      'products.view',
      'categories.view',
      'suppliers.view',
      'inventory.view',
      'inventory.manage'
  );

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('010', 'staff_assignments');
