-- 003: transaction type on sales. Existing sales are plain sales.
-- Only 'sale' can be created for now; 'rental' and 'service' are filled in by levels 4.2 and 4.3.
ALTER TABLE sales ADD COLUMN transaction_type TEXT NOT NULL DEFAULT 'sale'
    CHECK (transaction_type IN ('sale', 'rental', 'service'));
