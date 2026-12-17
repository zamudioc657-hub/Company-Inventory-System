-- 007: one rental equipment record can stand for several identical units.
ALTER TABLE rental_assets
    ADD COLUMN units INT NOT NULL DEFAULT 1,
    ADD CONSTRAINT chk_rental_units CHECK (units >= 1);
