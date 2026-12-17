CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS firearms (
    firearm_id             BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    asset_id               VARCHAR(50) NOT NULL,
    manufacturer           VARCHAR(150) NOT NULL,
    firearm_model          VARCHAR(150) NOT NULL,
    serial_number          VARCHAR(100) NOT NULL,
    caliber                VARCHAR(50) NOT NULL,
    acquisition_date       DATE NOT NULL,
    acquisition_source     VARCHAR(200) NOT NULL,
    ownership_info         VARCHAR(200) NOT NULL,
    registration_reference VARCHAR(255) NOT NULL DEFAULT '',
    asset_status           ENUM('ACTIVE', 'LOST', 'DISPOSED', 'TRANSFERRED')
                           NOT NULL DEFAULT 'ACTIVE',
    custody_status         ENUM('IN_STORAGE', 'ISSUED', 'IN_REPAIR',
                                'IN_TRANSIT', 'DISPOSED')
                           NOT NULL DEFAULT 'IN_STORAGE',
    current_custodian      VARCHAR(150) NOT NULL DEFAULT '',
    storage_location       VARCHAR(150) NOT NULL,
    created_by             INT UNSIGNED NOT NULL,
    updated_by             INT UNSIGNED NOT NULL,
    created_at             TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at             TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
                                   ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (firearm_id),
    UNIQUE KEY uq_firearms_asset_id (asset_id),
    UNIQUE KEY uq_firearms_serial_number (serial_number),
    KEY idx_firearms_status_asset (asset_status, asset_id),
    KEY idx_firearms_custody (custody_status, current_custodian),
    CONSTRAINT fk_firearms_created_by
        FOREIGN KEY (created_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_firearms_updated_by
        FOREIGN KEY (updated_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS firearm_events (
    firearm_event_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    firearm_id       BIGINT UNSIGNED NOT NULL,
    event_type       ENUM('REGISTERED', 'DETAILS_UPDATED', 'CUSTODY_CHANGED',
                          'STATUS_CHANGED', 'INSPECTION', 'MAINTENANCE',
                          'TRANSFER', 'DISPOSAL') NOT NULL,
    previous_value   TEXT NOT NULL,
    new_value        TEXT NOT NULL,
    event_reference  VARCHAR(100) NOT NULL DEFAULT '',
    details          TEXT NOT NULL,
    performed_by     INT UNSIGNED NOT NULL,
    occurred_at      TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY (firearm_event_id),
    KEY idx_firearm_events_timeline (firearm_id, occurred_at, firearm_event_id),
    KEY idx_firearm_events_actor (performed_by, occurred_at),
    CONSTRAINT fk_firearm_events_firearm
        FOREIGN KEY (firearm_id) REFERENCES firearms (firearm_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_firearm_events_user
        FOREIGN KEY (performed_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO permissions (permission_name)
VALUES ('firearms.manage');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'firearms.manage'
WHERE r.role_name IN ('super_admin', 'admin');

DELETE rp
FROM role_permissions rp
JOIN roles r ON r.role_id = rp.role_id
JOIN permissions p ON p.permission_id = rp.permission_id
WHERE r.role_name = 'staff'
  AND p.permission_name = 'firearms.manage';

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('017', 'firearm_registry');
