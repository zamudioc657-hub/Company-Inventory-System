CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

ALTER TABLE record_assignments
    ADD COLUMN IF NOT EXISTS stock_count_ref VARCHAR(32) NULL
        AFTER assignment_id,
    ADD COLUMN IF NOT EXISTS approval_status
        ENUM('NOT_REQUIRED', 'PENDING', 'APPROVED', 'REJECTED')
        NOT NULL DEFAULT 'NOT_REQUIRED' AFTER movement_id,
    ADD COLUMN IF NOT EXISTS approved_by INT UNSIGNED NULL
        AFTER approval_status,
    ADD COLUMN IF NOT EXISTS approved_at TIMESTAMP NULL
        AFTER approved_by,
    ADD COLUMN IF NOT EXISTS approval_notes VARCHAR(400) NULL
        AFTER approved_at;

UPDATE record_assignments
SET stock_count_ref = CONCAT('SC-', assignment_id)
WHERE assignment_type = 'STOCK_COUNT'
  AND stock_count_ref IS NULL;

UPDATE record_assignments
SET variance = actual_quantity - expected_quantity
WHERE assignment_type = 'STOCK_COUNT'
  AND actual_quantity IS NOT NULL
  AND expected_quantity IS NOT NULL;

SET @stock_count_ref_index_exists := (
    SELECT COUNT(*)
    FROM information_schema.STATISTICS
    WHERE TABLE_SCHEMA = DATABASE()
      AND TABLE_NAME = 'record_assignments'
      AND INDEX_NAME = 'uq_assignments_stock_count_ref'
);
SET @stock_count_ref_index_sql := IF(
    @stock_count_ref_index_exists = 0,
    'ALTER TABLE record_assignments ADD UNIQUE INDEX uq_assignments_stock_count_ref (stock_count_ref)',
    'SELECT 1'
);
PREPARE stock_count_ref_index_stmt FROM @stock_count_ref_index_sql;
EXECUTE stock_count_ref_index_stmt;
DEALLOCATE PREPARE stock_count_ref_index_stmt;

SET @approval_index_exists := (
    SELECT COUNT(*)
    FROM information_schema.STATISTICS
    WHERE TABLE_SCHEMA = DATABASE()
      AND TABLE_NAME = 'record_assignments'
      AND INDEX_NAME = 'idx_assignments_approval'
);
SET @approval_index_sql := IF(
    @approval_index_exists = 0,
    'ALTER TABLE record_assignments ADD INDEX idx_assignments_approval (approval_status, completed_at)',
    'SELECT 1'
);
PREPARE approval_index_stmt FROM @approval_index_sql;
EXECUTE approval_index_stmt;
DEALLOCATE PREPARE approval_index_stmt;

SET @approved_by_fk_exists := (
    SELECT COUNT(*)
    FROM information_schema.REFERENTIAL_CONSTRAINTS
    WHERE CONSTRAINT_SCHEMA = DATABASE()
      AND TABLE_NAME = 'record_assignments'
      AND CONSTRAINT_NAME = 'fk_assignments_approved_by'
);
SET @approved_by_fk_sql := IF(
    @approved_by_fk_exists = 0,
    'ALTER TABLE record_assignments ADD CONSTRAINT fk_assignments_approved_by FOREIGN KEY (approved_by) REFERENCES users (user_id) ON DELETE RESTRICT ON UPDATE CASCADE',
    'SELECT 1'
);
PREPARE approved_by_fk_stmt FROM @approved_by_fk_sql;
EXECUTE approved_by_fk_stmt;
DEALLOCATE PREPARE approved_by_fk_stmt;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('013', 'stock_count_history');
