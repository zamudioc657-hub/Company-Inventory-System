-- 005: payment status, payment history, and E-Wallet / Online Banking as methods.
-- NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE sales
    ADD COLUMN payment_channel VARCHAR(30) NULL,
    ADD COLUMN amount_paid DECIMAL(12,2) NOT NULL DEFAULT 0,
    ADD COLUMN payment_status VARCHAR(10) NOT NULL DEFAULT 'paid',
    ADD CONSTRAINT chk_sales_payment CHECK (amount_paid >= 0 AND payment_status IN ('paid', 'partial', 'unpaid', 'refunded'));
UPDATE sales SET amount_paid = total_amount WHERE status = 'completed';
UPDATE sales SET payment_status = 'refunded' WHERE status = 'voided';

CREATE TABLE payments (
    id         BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    sale_id    BIGINT UNSIGNED NOT NULL,
    user_id    INT UNSIGNED NOT NULL,
    kind       VARCHAR(10) NOT NULL,
    method     VARCHAR(30) NOT NULL,
    amount     DECIMAL(12,2) NOT NULL,
    created_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    KEY idx_payments_sale (sale_id),
    CONSTRAINT fk_pay_sale FOREIGN KEY (sale_id) REFERENCES sales(id) ON DELETE CASCADE,
    CONSTRAINT fk_pay_user FOREIGN KEY (user_id) REFERENCES users(id),
    CONSTRAINT chk_pay CHECK (kind IN ('payment', 'refund') AND amount > 0)
) ENGINE=InnoDB;
