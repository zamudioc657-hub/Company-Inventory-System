CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

INSERT IGNORE INTO permissions (permission_name) VALUES ('audit.view');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'audit.view'
WHERE r.role_name IN ('super_admin', 'admin');

CREATE TABLE IF NOT EXISTS audit_logs (
    audit_id       BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    actor_user_id  INT UNSIGNED NULL,
    action_name    VARCHAR(100) NOT NULL,
    entity_type    VARCHAR(50) NOT NULL,
    entity_id      VARCHAR(64) NULL,
    description    VARCHAR(500) NOT NULL,
    created_at     TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (audit_id),
    KEY idx_audit_created_at (created_at, audit_id),
    KEY idx_audit_actor_time (actor_user_id, created_at),
    KEY idx_audit_entity (entity_type, entity_id, created_at),
    CONSTRAINT fk_audit_actor
        FOREIGN KEY (actor_user_id) REFERENCES users (user_id)
        ON DELETE SET NULL ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('005', 'audit_logging');
