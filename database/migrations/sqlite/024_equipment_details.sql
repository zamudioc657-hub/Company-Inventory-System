-- 024: more details of equipment: caliber (needed to match firearms with ammunition) and notes. Additive only.
ALTER TABLE member_equipment ADD COLUMN caliber TEXT;
ALTER TABLE member_equipment ADD COLUMN notes TEXT;
ALTER TABLE rental_assets ADD COLUMN caliber TEXT;
