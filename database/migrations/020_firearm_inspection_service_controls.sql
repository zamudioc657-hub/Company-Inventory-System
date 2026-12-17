USE inventory_db;

-- Firearm inspection and maintenance controls.
--
-- Adds the OUT_OF_SERVICE asset status, current inspection / maintenance /
-- clearance fields on each firearm, and a CLEARANCE event type, plus the
-- dedicated firearms.clear_service permission that is required to return an
-- out-of-service firearm to service.
--
-- Run once. The columns use IF NOT EXISTS, but the foreign keys do not, so a
-- partially applied run must be inspected before it is repeated.

ALTER TABLE firearms
    MODIFY asset_status ENUM('ACTIVE', 'LOST', 'DISPOSED', 'TRANSFERRED',
                             'OUT_OF_SERVICE')
        NOT NULL DEFAULT 'ACTIVE';

ALTER TABLE firearm_events
    MODIFY event_type ENUM('REGISTERED', 'DETAILS_UPDATED', 'CUSTODY_CHANGED',
                           'STATUS_CHANGED', 'INSPECTION', 'MAINTENANCE',
                           'TRANSFER', 'DISPOSAL', 'CLEARANCE') NOT NULL;

ALTER TABLE firearms
    ADD COLUMN IF NOT EXISTS last_inspection_date DATE NULL
        AFTER storage_location,
    ADD COLUMN IF NOT EXISTS next_inspection_due DATE NULL
        AFTER last_inspection_date,
    ADD COLUMN IF NOT EXISTS last_inspection_result
        ENUM('PASS', 'FAIL', 'NEEDS_MAINTENANCE') NULL
        AFTER next_inspection_due,
    ADD COLUMN IF NOT EXISTS last_inspected_by INT UNSIGNED NULL
        AFTER last_inspection_result,
    ADD COLUMN IF NOT EXISTS maintenance_status
        ENUM('NONE', 'PENDING', 'IN_PROGRESS', 'COMPLETED')
        NOT NULL DEFAULT 'NONE'
        AFTER last_inspected_by,
    ADD COLUMN IF NOT EXISTS maintenance_completed_date DATE NULL
        AFTER maintenance_status,
    ADD COLUMN IF NOT EXISTS cleared_for_service TINYINT(1) NOT NULL DEFAULT 1
        AFTER maintenance_completed_date,
    ADD COLUMN IF NOT EXISTS reinspection_required TINYINT(1) NOT NULL DEFAULT 0
        AFTER cleared_for_service,
    ADD COLUMN IF NOT EXISTS cleared_by INT UNSIGNED NULL
        AFTER reinspection_required,
    ADD COLUMN IF NOT EXISTS cleared_at DATETIME NULL
        AFTER cleared_by;

ALTER TABLE firearms
    ADD CONSTRAINT fk_firearms_last_inspected_by
        FOREIGN KEY (last_inspected_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    ADD CONSTRAINT fk_firearms_cleared_by
        FOREIGN KEY (cleared_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    ADD KEY idx_firearms_next_inspection (next_inspection_due);

-- Carry existing inspection history forward: the most recent recorded
-- inspection date and the user who recorded it. The result of historical
-- inspections was never captured, so it stays NULL (shown as "not recorded").
UPDATE firearms f
SET f.last_inspection_date = (
        SELECT MAX(STR_TO_DATE(e.new_value, '%Y-%m-%d'))
        FROM firearm_events e
        WHERE e.firearm_id = f.firearm_id
          AND e.event_type = 'INSPECTION'
          AND e.new_value REGEXP '^[0-9]{4}-[0-9]{2}-[0-9]{2}$'
    ),
    f.last_inspected_by = (
        SELECT e.performed_by
        FROM firearm_events e
        WHERE e.firearm_id = f.firearm_id
          AND e.event_type = 'INSPECTION'
        ORDER BY e.occurred_at DESC, e.firearm_event_id DESC
        LIMIT 1
    )
WHERE f.last_inspection_date IS NULL;

-- Only users holding this permission may return an out-of-service firearm to
-- service. It is granted to Super Admin and Admin by default and can be
-- withdrawn from Admin on the Roles & Permissions page. Staff cannot hold it.
INSERT IGNORE INTO permissions (permission_name)
VALUES ('firearms.clear_service');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'firearms.clear_service'
WHERE r.role_name IN ('super_admin', 'admin');

DELETE rp
FROM role_permissions rp
JOIN roles r ON r.role_id = rp.role_id
JOIN permissions p ON p.permission_id = rp.permission_id
WHERE r.role_name = 'staff'
  AND p.permission_name = 'firearms.clear_service';

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('020', 'firearm_inspection_service_controls');
