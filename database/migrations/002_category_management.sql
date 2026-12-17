-- Add category deactivation support to databases created before 001 included it.
-- Safe to re-run on MariaDB/MySQL versions without ADD COLUMN IF NOT EXISTS.
USE inventory_db;

SET @category_active_exists := (
    SELECT COUNT(*)
    FROM information_schema.COLUMNS
    WHERE TABLE_SCHEMA = DATABASE()
      AND TABLE_NAME = 'categories'
      AND COLUMN_NAME = 'is_active'
);

SET @category_active_sql := IF(
    @category_active_exists = 0,
    'ALTER TABLE categories ADD COLUMN is_active BOOLEAN NOT NULL DEFAULT TRUE AFTER description',
    'SELECT 1'
);
PREPARE category_active_stmt FROM @category_active_sql;
EXECUTE category_active_stmt;
DEALLOCATE PREPARE category_active_stmt;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('002', 'category_management');
