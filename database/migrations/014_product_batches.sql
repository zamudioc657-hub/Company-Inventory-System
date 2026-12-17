CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS stock_batches (
    batch_id           BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    product_id         INT UNSIGNED NOT NULL,
    batch_number       VARCHAR(100) NOT NULL,
    manufacturing_date DATE NULL,
    expiration_date    DATE NULL,
    received_quantity  INT NOT NULL,
    remaining_quantity INT NOT NULL,
    supplier_reference VARCHAR(100) NULL,
    received_at        TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY (batch_id),
    KEY idx_stock_batches_fefo
        (product_id, expiration_date, batch_id),
    CONSTRAINT chk_stock_batch_received CHECK (received_quantity > 0),
    CONSTRAINT chk_stock_batch_remaining CHECK
        (remaining_quantity >= 0 AND remaining_quantity <= received_quantity),
    CONSTRAINT chk_stock_batch_dates CHECK
        (manufacturing_date IS NULL OR expiration_date IS NULL OR
         manufacturing_date <= expiration_date),
    CONSTRAINT fk_stock_batch_product
        FOREIGN KEY (product_id) REFERENCES products (product_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS stock_batch_allocations (
    movement_id BIGINT UNSIGNED NOT NULL,
    batch_id    BIGINT UNSIGNED NOT NULL,
    quantity    INT NOT NULL,

    PRIMARY KEY (movement_id, batch_id),
    KEY idx_stock_batch_allocations_batch (batch_id, movement_id),
    CONSTRAINT chk_stock_batch_allocation_quantity CHECK (quantity > 0),
    CONSTRAINT fk_stock_batch_allocation_movement
        FOREIGN KEY (movement_id) REFERENCES stock_movements (movement_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_stock_batch_allocation_batch
        FOREIGN KEY (batch_id) REFERENCES stock_batches (batch_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('014', 'product_batches');
