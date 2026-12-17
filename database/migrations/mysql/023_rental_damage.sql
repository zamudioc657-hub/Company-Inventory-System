-- 023: rented equipment that comes back damaged. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE rentals ADD COLUMN damaged TINYINT(1) NOT NULL DEFAULT 0;
ALTER TABLE rentals ADD COLUMN damage_notes VARCHAR(255) NULL;
ALTER TABLE rentals ADD COLUMN damage_cost DECIMAL(12,2) NOT NULL DEFAULT 0;
ALTER TABLE rentals ADD COLUMN damage_status VARCHAR(10) NOT NULL DEFAULT '';
