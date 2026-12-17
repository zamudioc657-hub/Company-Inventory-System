-- 023: rented equipment that comes back damaged (Damage reports). Additive only.
ALTER TABLE rentals ADD COLUMN damaged INTEGER NOT NULL DEFAULT 0;
ALTER TABLE rentals ADD COLUMN damage_notes TEXT;
ALTER TABLE rentals ADD COLUMN damage_cost REAL NOT NULL DEFAULT 0;
ALTER TABLE rentals ADD COLUMN damage_status TEXT NOT NULL DEFAULT '';  -- '' = not damaged, open, repaired
