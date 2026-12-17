-- 006: walk-in customers are customer records too, with their presented ID and firearm requirements.
ALTER TABLE members ADD COLUMN customer_type TEXT NOT NULL DEFAULT 'member' CHECK (customer_type IN ('member', 'walkin'));
ALTER TABLE members ADD COLUMN id_type TEXT;
ALTER TABLE members ADD COLUMN id_number TEXT;
ALTER TABLE members ADD COLUMN ltap_no TEXT;
ALTER TABLE members ADD COLUMN lto_no TEXT;
ALTER TABLE members ADD COLUMN firearm_validity TEXT;
ALTER TABLE members ADD COLUMN firearm_license_no TEXT;