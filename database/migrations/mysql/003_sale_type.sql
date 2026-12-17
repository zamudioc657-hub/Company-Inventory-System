-- 003: transaction type on sales. Existing sales are plain sales.
-- Only 'sale' can be created for now; 'rental' and 'service' are filled in by levels 4.2 and 4.3.
-- NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE sales
    ADD COLUMN transaction_type VARCHAR(20) NOT NULL DEFAULT 'sale',
    ADD CONSTRAINT chk_sales_type CHECK (transaction_type IN ('sale', 'rental', 'service'));
