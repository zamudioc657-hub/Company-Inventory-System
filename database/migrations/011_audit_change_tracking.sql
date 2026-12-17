CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

ALTER TABLE audit_logs
    ADD COLUMN IF NOT EXISTS previous_value TEXT NULL AFTER description,
    ADD COLUMN IF NOT EXISTS new_value TEXT NULL AFTER previous_value;

ALTER TABLE schema_migrations
    ADD COLUMN IF NOT EXISTS version VARCHAR(3) NULL FIRST;

UPDATE schema_migrations
SET version = CASE
        WHEN migration_name LIKE '%001%' OR
             migration_name LIKE '%initial_scheme%' OR
             migration_name LIKE '%initial_schema%' THEN '001'
        WHEN migration_name LIKE '%002%' OR
             migration_name LIKE '%category_management%' THEN '002'
        WHEN migration_name LIKE '%003%' OR
             migration_name LIKE '%authentication%' THEN '003'
        WHEN migration_name LIKE '%004%' OR
             migration_name LIKE '%roles_permissions%' THEN '004'
        WHEN migration_name LIKE '%005%' OR
             migration_name LIKE '%audit_logging%' THEN '005'
        WHEN migration_name LIKE '%006%' OR
             migration_name LIKE '%system_administration_permissions%' THEN '006'
        WHEN migration_name LIKE '%007%' OR
             migration_name LIKE '%general_system_settings%' THEN '007'
        WHEN migration_name LIKE '%008%' OR
             migration_name LIKE '%role_permission_alignment%' THEN '008'
        WHEN migration_name LIKE '%009%' OR
             migration_name LIKE '%super_admin_sitemap%' THEN '009'
        WHEN migration_name LIKE '%010%' OR
             migration_name LIKE '%staff_assignments%' THEN '010'
        WHEN migration_name LIKE '%011%' OR
             migration_name LIKE '%audit_change_tracking%' THEN '011'
        ELSE version
    END,
    migration_name = CASE
        WHEN migration_name LIKE '%001%' OR
             migration_name LIKE '%initial_scheme%' OR
             migration_name LIKE '%initial_schema%' THEN 'initial_scheme'
        WHEN migration_name LIKE '%002%' OR
             migration_name LIKE '%category_management%' THEN 'category_management'
        WHEN migration_name LIKE '%003%' OR
             migration_name LIKE '%authentication%' THEN 'authentication'
        WHEN migration_name LIKE '%004%' OR
             migration_name LIKE '%roles_permissions%' THEN 'roles_permissions'
        WHEN migration_name LIKE '%005%' OR
             migration_name LIKE '%audit_logging%' THEN 'audit_logging'
        WHEN migration_name LIKE '%006%' OR
             migration_name LIKE '%system_administration_permissions%' THEN 'system_administration_permissions'
        WHEN migration_name LIKE '%007%' OR
             migration_name LIKE '%general_system_settings%' THEN 'general_system_settings'
        WHEN migration_name LIKE '%008%' OR
             migration_name LIKE '%role_permission_alignment%' THEN 'role_permission_alignment'
        WHEN migration_name LIKE '%009%' OR
             migration_name LIKE '%super_admin_sitemap%' THEN 'super_admin_sitemap'
        WHEN migration_name LIKE '%010%' OR
             migration_name LIKE '%staff_assignments%' THEN 'staff_assignments'
        WHEN migration_name LIKE '%011%' OR
             migration_name LIKE '%audit_change_tracking%' THEN 'audit_change_tracking'
        ELSE migration_name
    END
WHERE version IS NULL;

ALTER TABLE schema_migrations
    MODIFY COLUMN version VARCHAR(3) NOT NULL;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('011', 'audit_change_tracking');
