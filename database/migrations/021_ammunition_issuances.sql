USE inventory_db;

CREATE TABLE IF NOT EXISTS ammunition_issuances (
    issuance_id           BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    customer_id           INT UNSIGNED NULL,
    product_id            INT UNSIGNED NOT NULL,
    transaction_id        BIGINT UNSIGNED NULL,
    movement_id           BIGINT UNSIGNED NOT NULL,
    quantity_issued       INT NOT NULL,
    issuance_type         ENUM('CUSTOMER', 'RANGE_CONSUMPTION') NOT NULL,
    transaction_reference VARCHAR(100) NOT NULL DEFAULT '',
    issued_by             INT UNSIGNED NOT NULL,
    issued_at             DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
    notes                 VARCHAR(500) NULL,

    PRIMARY KEY (issuance_id),
    UNIQUE KEY uq_ammunition_issuances_movement (movement_id),
    KEY idx_ammunition_issuances_customer (customer_id, issued_at),
    KEY idx_ammunition_issuances_product (product_id, issued_at),
    KEY idx_ammunition_issuances_transaction (transaction_id),
    KEY idx_ammunition_issuances_issuer (issued_by, issued_at),
    CONSTRAINT chk_ammunition_issuance_quantity CHECK (quantity_issued > 0),
    CONSTRAINT fk_ammunition_issuances_customer
        FOREIGN KEY (customer_id) REFERENCES customers (customer_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_ammunition_issuances_product
        FOREIGN KEY (product_id) REFERENCES products (product_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_ammunition_issuances_transaction
        FOREIGN KEY (transaction_id) REFERENCES customer_transactions (transaction_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_ammunition_issuances_movement
        FOREIGN KEY (movement_id) REFERENCES stock_movements (movement_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_ammunition_issuances_issuer
        FOREIGN KEY (issued_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

DELIMITER //

CREATE TRIGGER trg_ammunition_issuances_bi
BEFORE INSERT ON ammunition_issuances
FOR EACH ROW
BEGIN
    IF NEW.issuance_type = 'CUSTOMER' AND NEW.customer_id IS NULL THEN
        SIGNAL SQLSTATE '45000'
            SET MESSAGE_TEXT = 'customer_id is required when issuance_type is CUSTOMER';
    END IF;
END//

CREATE TRIGGER trg_ammunition_issuances_bu
BEFORE UPDATE ON ammunition_issuances
FOR EACH ROW
BEGIN
    IF NEW.issuance_type = 'CUSTOMER' AND NEW.customer_id IS NULL THEN
        SIGNAL SQLSTATE '45000'
            SET MESSAGE_TEXT = 'customer_id is required when issuance_type is CUSTOMER';
    END IF;
END//

DELIMITER ;

CREATE TABLE IF NOT EXISTS ammunition_issuance_batches (
    issuance_batch_id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    issuance_id       BIGINT UNSIGNED NOT NULL,
    batch_id          BIGINT UNSIGNED NOT NULL,
    quantity_issued   INT NOT NULL,

    PRIMARY KEY (issuance_batch_id),
    UNIQUE KEY uq_ammunition_issuance_batch (issuance_id, batch_id),
    KEY idx_ammunition_issuance_batches_batch (batch_id),
    CONSTRAINT chk_ammunition_issuance_batch_quantity
        CHECK (quantity_issued > 0),
    CONSTRAINT fk_ammunition_issuance_batches_issuance
        FOREIGN KEY (issuance_id) REFERENCES ammunition_issuances (issuance_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_ammunition_issuance_batches_batch
        FOREIGN KEY (batch_id) REFERENCES stock_batches (batch_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('021', 'ammunition_issuances');