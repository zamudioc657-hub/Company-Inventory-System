USE inventory_db;

CREATE TABLE IF NOT EXISTS firearm_issues (
    firearm_issue_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    firearm_id BIGINT UNSIGNED NOT NULL,

    issued_to VARCHAR(150) NOT NULL,
    issued_by INT UNSIGNED NOT NULL,
    issued_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,

    returned_at DATETIME NULL,
    received_by INT UNSIGNED NULL,

    return_condition ENUM(
        'GOOD',
        'DAMAGED',
        'NEEDS_INSPECTION'
    ) NULL,

    issue_remarks TEXT NULL,
    return_remarks TEXT NULL,

    active_firearm_id BIGINT UNSIGNED NULL,

    PRIMARY KEY (firearm_issue_id),

    UNIQUE KEY uq_firearm_issues_one_active (
        active_firearm_id
    ),

    KEY idx_firearm_issues_firearm (
        firearm_id,
        issued_at
    ),

    KEY idx_firearm_issues_issuer (
        issued_by,
        issued_at
    ),

    KEY idx_firearm_issues_receiver (
        received_by,
        returned_at
    ),

    CONSTRAINT fk_firearm_issues_firearm
        FOREIGN KEY (firearm_id)
        REFERENCES firearms (firearm_id)
        ON DELETE RESTRICT
        ON UPDATE CASCADE,

    CONSTRAINT fk_firearm_issues_issuer
        FOREIGN KEY (issued_by)
        REFERENCES users (user_id)
        ON DELETE RESTRICT
        ON UPDATE CASCADE,

    CONSTRAINT fk_firearm_issues_receiver
        FOREIGN KEY (received_by)
        REFERENCES users (user_id)
        ON DELETE RESTRICT
        ON UPDATE CASCADE
) ENGINE=InnoDB
DEFAULT CHARSET=utf8mb4
COLLATE=utf8mb4_unicode_ci;

DELIMITER $$

DROP TRIGGER IF EXISTS trg_firearm_issues_active_before_insert$$
DROP TRIGGER IF EXISTS trg_firearm_issues_active_before_update$$

CREATE TRIGGER trg_firearm_issues_active_before_insert
BEFORE INSERT ON firearm_issues
FOR EACH ROW
BEGIN
    SET NEW.active_firearm_id = CASE
        WHEN NEW.returned_at IS NULL THEN NEW.firearm_id
        ELSE NULL
    END;
END$$

CREATE TRIGGER trg_firearm_issues_active_before_update
BEFORE UPDATE ON firearm_issues
FOR EACH ROW
BEGIN
    SET NEW.active_firearm_id = CASE
        WHEN NEW.returned_at IS NULL THEN NEW.firearm_id
        ELSE NULL
    END;
END$$

DELIMITER ;

INSERT IGNORE INTO schema_migrations (
    version,
    migration_name
)
VALUES (
    '019',
    'firearm_issuance_returns'
);