CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS purchase_orders (
    purchase_order_id INT UNSIGNED NOT NULL AUTO_INCREMENT,
    supplier_id       INT UNSIGNED NOT NULL,
    status            ENUM('pending', 'approved', 'received', 'cancelled')
                      NOT NULL DEFAULT 'pending',
    created_by        INT UNSIGNED NOT NULL,
    notes             VARCHAR(500) NULL,
    created_at        TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at        TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
                                  ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (purchase_order_id),
    KEY idx_purchase_orders_status_created (status, created_at),
    KEY idx_purchase_orders_supplier (supplier_id),
    CONSTRAINT fk_purchase_orders_supplier
        FOREIGN KEY (supplier_id) REFERENCES suppliers (supplier_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_purchase_orders_creator
        FOREIGN KEY (created_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS purchase_order_items (
    purchase_order_item_id INT UNSIGNED NOT NULL AUTO_INCREMENT,
    purchase_order_id      INT UNSIGNED NOT NULL,
    product_id             INT UNSIGNED NOT NULL,
    requested_quantity     INT NOT NULL,

    PRIMARY KEY (purchase_order_item_id),
    UNIQUE KEY uq_purchase_order_product (purchase_order_id, product_id),
    KEY idx_purchase_order_items_product (product_id),
    CONSTRAINT chk_purchase_order_quantity CHECK (requested_quantity > 0),
    CONSTRAINT fk_purchase_order_items_order
        FOREIGN KEY (purchase_order_id)
        REFERENCES purchase_orders (purchase_order_id)
        ON DELETE CASCADE ON UPDATE CASCADE,
    CONSTRAINT fk_purchase_order_items_product
        FOREIGN KEY (product_id) REFERENCES products (product_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS purchase_order_status_history (
    history_id        BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    purchase_order_id INT UNSIGNED NOT NULL,
    status            ENUM('pending', 'approved', 'received', 'cancelled')
                      NOT NULL,
    changed_by        INT UNSIGNED NOT NULL,
    changed_at        TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    note              VARCHAR(500) NULL,

    PRIMARY KEY (history_id),
    KEY idx_purchase_order_history (purchase_order_id, changed_at),
    CONSTRAINT fk_purchase_order_history_order
        FOREIGN KEY (purchase_order_id)
        REFERENCES purchase_orders (purchase_order_id)
        ON DELETE CASCADE ON UPDATE CASCADE,
    CONSTRAINT fk_purchase_order_history_user
        FOREIGN KEY (changed_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO permissions (permission_name)
VALUES ('purchases.manage');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'purchases.manage'
WHERE r.role_name IN ('admin', 'super_admin');

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('012', 'purchase_orders');
