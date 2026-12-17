CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS ammunition_details (
    product_id                 INT UNSIGNED NOT NULL,
    manufacturer               VARCHAR(150) NOT NULL,
    caliber                    VARCHAR(50) NOT NULL,
    product_type               VARCHAR(100) NOT NULL,
    packaging_unit             VARCHAR(30) NOT NULL,
    units_per_package          INT NOT NULL,
    supplier_reference         VARCHAR(100) NULL,
    documentation_reference    VARCHAR(255) NULL,
    storage_location           VARCHAR(100) NULL,
    regulatory_classification  VARCHAR(100) NULL,

    PRIMARY KEY (product_id),
    CONSTRAINT chk_ammunition_units_per_package
        CHECK (units_per_package > 0),
    CONSTRAINT fk_ammunition_details_product
        FOREIGN KEY (product_id) REFERENCES products (product_id)
        ON DELETE CASCADE ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('016', 'ammunition_inventory');
