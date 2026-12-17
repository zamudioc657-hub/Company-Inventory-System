-- 005: payment status, payment history, and E-Wallet / Online Banking as methods.
-- payment_method keeps its original three values; payment_channel names the newer ones,
-- so no table has to be rebuilt. Existing sales: completed = paid in full, voided = refunded.
ALTER TABLE sales ADD COLUMN payment_channel TEXT;
ALTER TABLE sales ADD COLUMN amount_paid REAL NOT NULL DEFAULT 0 CHECK (amount_paid >= 0);
ALTER TABLE sales ADD COLUMN payment_status TEXT NOT NULL DEFAULT 'paid'
    CHECK (payment_status IN ('paid', 'partial', 'unpaid', 'refunded'));
UPDATE sales SET amount_paid = total_amount WHERE status = 'completed';
UPDATE sales SET payment_status = 'refunded' WHERE status = 'voided';

CREATE TABLE payments (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    sale_id    INTEGER NOT NULL REFERENCES sales(id) ON DELETE CASCADE,
    user_id    INTEGER NOT NULL REFERENCES users(id),
    kind       TEXT NOT NULL CHECK (kind IN ('payment', 'refund')),
    method     TEXT NOT NULL,
    amount     REAL NOT NULL CHECK (amount > 0),
    created_at TEXT NOT NULL
);
CREATE INDEX idx_payments_sale ON payments(sale_id);
