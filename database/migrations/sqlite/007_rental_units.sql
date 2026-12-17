-- 007: one rental equipment record can stand for several identical units.
ALTER TABLE rental_assets ADD COLUMN units INTEGER NOT NULL DEFAULT 1 CHECK (units >= 1);
