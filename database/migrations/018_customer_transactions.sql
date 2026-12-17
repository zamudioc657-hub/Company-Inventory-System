CREATE DATABASE IF NOT EXISTS inventory_db
    CHARACTER SET utf8mb4
    COLLATE utf8mb4_unicode_ci;

USE inventory_db;

CREATE TABLE IF NOT EXISTS customers (
    customer_id            INT UNSIGNED NOT NULL AUTO_INCREMENT,
    first_name             VARCHAR(100) NOT NULL,
    last_name              VARCHAR(100) NOT NULL,
    email                  VARCHAR(254) NOT NULL DEFAULT '',
    phone                  VARCHAR(50) NOT NULL DEFAULT '',
    verification_status    ENUM('NOT_VERIFIED', 'VERIFIED', 'REJECTED')
                           NOT NULL DEFAULT 'NOT_VERIFIED',
    verification_method    ENUM('GOVERNMENT_ID', 'PASSPORT', 'OTHER') NULL,
    verification_reference VARCHAR(100) NOT NULL DEFAULT '',
    verified_by            INT UNSIGNED NULL,
    verified_at            TIMESTAMP NULL,
    membership_type        VARCHAR(100) NOT NULL DEFAULT '',
    membership_status      ENUM('NONE', 'ACTIVE', 'SUSPENDED', 'EXPIRED')
                           NOT NULL DEFAULT 'NONE',
    membership_starts_at   DATE NULL,
    membership_ends_at     DATE NULL,
    created_by             INT UNSIGNED NOT NULL,
    updated_by             INT UNSIGNED NOT NULL,
    created_at             TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at             TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
                                   ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (customer_id),
    KEY idx_customers_name (last_name, first_name),
    KEY idx_customers_verification (verification_status),
    KEY idx_customers_membership (membership_status),
    CONSTRAINT fk_customers_creator
        FOREIGN KEY (created_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_customers_updater
        FOREIGN KEY (updated_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_customers_verified_by
        FOREIGN KEY (verified_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS customer_transactions (
    transaction_id    BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    customer_id       INT UNSIGNED NOT NULL,
    transaction_type  ENUM('SALE', 'SERVICE', 'RENTAL') NOT NULL,
    description       VARCHAR(500) NOT NULL,
    amount            DECIMAL(12,2) NOT NULL,
    transaction_status ENUM('OPEN', 'COMPLETED', 'CANCELLED')
                       NOT NULL DEFAULT 'OPEN',
    rental_due_date   DATE NULL,
    receipt_number    VARCHAR(30) NOT NULL DEFAULT '',
    created_by        INT UNSIGNED NOT NULL,
    updated_by        INT UNSIGNED NOT NULL,
    created_at        TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at        TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
                              ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (transaction_id),
    UNIQUE KEY uq_customer_transactions_receipt (receipt_number),
    KEY idx_customer_transactions_customer_date
        (customer_id, created_at, transaction_id),
    KEY idx_customer_transactions_status (transaction_status),
    CONSTRAINT chk_customer_transaction_amount CHECK (amount >= 0),
    CONSTRAINT chk_customer_rental_due_date
        CHECK ((transaction_type = 'RENTAL' AND rental_due_date IS NOT NULL)
            OR (transaction_type <> 'RENTAL' AND rental_due_date IS NULL)),
    CONSTRAINT fk_customer_transactions_customer
        FOREIGN KEY (customer_id) REFERENCES customers (customer_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_customer_transactions_creator
        FOREIGN KEY (created_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_customer_transactions_updater
        FOREIGN KEY (updated_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

CREATE TABLE IF NOT EXISTS customer_payments (
    payment_id       BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    transaction_id   BIGINT UNSIGNED NOT NULL,
    payment_type     ENUM('PAYMENT', 'REFUND') NOT NULL,
    amount           DECIMAL(12,2) NOT NULL,
    payment_method   ENUM('CASH', 'CARD', 'BANK_TRANSFER', 'OTHER') NOT NULL,
    payment_status   ENUM('PENDING', 'COMPLETED', 'FAILED', 'VOID')
                     NOT NULL DEFAULT 'PENDING',
    payment_reference VARCHAR(100) NOT NULL DEFAULT '',
    recorded_by      INT UNSIGNED NOT NULL,
    updated_by       INT UNSIGNED NOT NULL,
    created_at       TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at       TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
                             ON UPDATE CURRENT_TIMESTAMP,

    PRIMARY KEY (payment_id),
    KEY idx_customer_payments_transaction
        (transaction_id, created_at, payment_id),
    KEY idx_customer_payments_status (payment_status),
    CONSTRAINT chk_customer_payment_amount CHECK (amount > 0),
    CONSTRAINT fk_customer_payments_transaction
        FOREIGN KEY (transaction_id)
        REFERENCES customer_transactions (transaction_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_customer_payments_recorder
        FOREIGN KEY (recorded_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE,
    CONSTRAINT fk_customer_payments_updater
        FOREIGN KEY (updated_by) REFERENCES users (user_id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB
  DEFAULT CHARSET=utf8mb4
  COLLATE=utf8mb4_unicode_ci;

INSERT IGNORE INTO permissions (permission_name)
VALUES ('customers.manage');

INSERT IGNORE INTO role_permissions (role_id, permission_id)
SELECT r.role_id, p.permission_id
FROM roles r
JOIN permissions p ON p.permission_name = 'customers.manage'
WHERE r.role_name IN ('super_admin', 'admin');

DELETE rp
FROM role_permissions rp
JOIN roles r ON r.role_id = rp.role_id
JOIN permissions p ON p.permission_id = rp.permission_id
WHERE r.role_name = 'staff'
  AND p.permission_name = 'customers.manage';

INSERT IGNORE INTO schema_migrations (version, migration_name)
VALUES ('018', 'customer_transactions');
