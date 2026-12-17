-- 006: walk-in customers are customer records too. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE members
    ADD COLUMN customer_type VARCHAR(10) NOT NULL DEFAULT 'member',
    ADD COLUMN id_type VARCHAR(40) NULL,
    ADD COLUMN id_number VARCHAR(40) NULL,
    ADD COLUMN ltap_no VARCHAR(40) NULL,
    ADD COLUMN lto_no VARCHAR(40) NULL,
    ADD COLUMN firearm_validity VARCHAR(10) NULL,
    ADD COLUMN firearm_license_no VARCHAR(40) NULL,
    ADD CONSTRAINT chk_members_type CHECK (customer_type IN ('member', 'walkin'));