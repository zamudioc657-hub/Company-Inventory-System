-- 001_initial_scheme.sql
-- Unified initial schema for categories, suppliers, products, and stock
-- movement history.
--
-- Categories are normalized into their own table (products.category_id),
-- rather than stored as free-form product text. products.quantity is the
-- current on-hand count; stock_movements records its movement history.
-- User/role management and audit ownership fields are not part of either
-- source schema and remain out of scope here.
--
-- Apply with (prompts for the password):
--   mysql -u <admin_user> -p < database/migrations/001_initial_scheme.sql
--
-- Safe to re-run: every statement is guarded with IF NOT EXISTS.

CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS schema_migrations (
    version        VARCHAR(3)   NOT NULL,
    migration_name VARCHAR(100) NOT NULL,
    applied_at     TIMESTAMP    NOT NULL DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY (version),
    UNIQUE KEY uq_schema_migrations_name (migration_name)
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS categories (
    category_id   INT UNSIGNED NOT NULL AUTO_INCREMENT,
    category_name VARCHAR(100)  NOT NULL,
    description   TEXT          NULL,
    is_active     BOOLEAN       NOT NULL DEFAULT TRUE,
    created_at    TIMESTAMP     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at    TIMESTAMP     NOT NULL DEFAULT CURRENT_TIMESTAMP
                                ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (category_id),
    UNIQUE KEY uq_categories_name (category_name)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS suppliers (
    supplier_id   INT UNSIGNED NOT NULL AUTO_INCREMENT,
    supplier_name VARCHAR(150)  NOT NULL,
    contact_name  VARCHAR(100)  NULL,
    email         VARCHAR(150)  NULL,
    phone         VARCHAR(50)   NULL,
    address       TEXT          NULL,
    is_active     BOOLEAN       NOT NULL DEFAULT TRUE,
    created_at    TIMESTAMP     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at    TIMESTAMP     NOT NULL DEFAULT CURRENT_TIMESTAMP
                                ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (supplier_id),
    UNIQUE KEY uq_suppliers_name (supplier_name)
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS products (
    product_id    INT UNSIGNED NOT NULL AUTO_INCREMENT,
    sku           VARCHAR(50)   NOT NULL,
    product_name  VARCHAR(150)  NOT NULL,
    description   TEXT          NULL,
    category_id   INT UNSIGNED  NULL,
    supplier_id   INT UNSIGNED  NULL,
    -- Money is stored as DECIMAL, never FLOAT/DOUBLE. In C++ it is handled as
    -- integer cents (see include/domain/Money.h).
    unit_price    DECIMAL(12,2) NOT NULL DEFAULT 0.00,
    quantity      INT           NOT NULL DEFAULT 0,
    reorder_level INT           NOT NULL DEFAULT 0,
    unit          VARCHAR(20)   NOT NULL DEFAULT 'pcs',
    is_active     BOOLEAN       NOT NULL DEFAULT TRUE,
    created_at    TIMESTAMP     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at    TIMESTAMP     NOT NULL DEFAULT CURRENT_TIMESTAMP
                                ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (product_id),
    UNIQUE KEY uq_products_sku (sku),
    KEY idx_products_name (product_name),
    KEY idx_products_category (category_id),
    KEY idx_products_supplier (supplier_id),

    CONSTRAINT chk_products_price    CHECK (unit_price >= 0),
    CONSTRAINT chk_products_quantity CHECK (quantity >= 0),
    CONSTRAINT chk_products_reorder  CHECK (reorder_level >= 0),

    -- RESTRICT: a category/supplier in use cannot be deleted; deactivate it.
    CONSTRAINT fk_products_category
        FOREIGN KEY (category_id) REFERENCES categories (category_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_products_supplier
        FOREIGN KEY (supplier_id) REFERENCES suppliers (supplier_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS stock_movements (
    movement_id    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    product_id     INT UNSIGNED    NOT NULL,
    movement_type  ENUM('IN', 'OUT', 'ADJUSTMENT') NOT NULL,
    quantity_change DECIMAL(12,3)  NOT NULL,
    reference_no   VARCHAR(100)    NULL,
    notes          VARCHAR(500)    NULL,
    created_at     TIMESTAMP       NOT NULL DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY (movement_id),
    KEY idx_stock_product_date (product_id, created_at),
    CONSTRAINT chk_stock_movement_nonzero CHECK (quantity_change <> 0),
    CONSTRAINT fk_stock_movement_product
        FOREIGN KEY (product_id) REFERENCES products (product_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('001', 'initial_scheme');
