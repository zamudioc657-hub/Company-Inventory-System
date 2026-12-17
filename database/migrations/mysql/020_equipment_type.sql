-- 020: equipment type, to recognise firearms. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE rental_assets ADD COLUMN equipment_type VARCHAR(20) NOT NULL DEFAULT 'other';
ALTER TABLE member_equipment ADD COLUMN equipment_type VARCHAR(20) NOT NULL DEFAULT 'other';
-- existing records are classified by their name where it is obvious; check them afterwards
UPDATE rental_assets SET equipment_type = 'pistol' WHERE LOWER(name) LIKE '%pistol%';
UPDATE rental_assets SET equipment_type = 'rifle' WHERE LOWER(name) LIKE '%rifle%';
UPDATE rental_assets SET equipment_type = 'shotgun' WHERE LOWER(name) LIKE '%shotgun%';
UPDATE rental_assets SET equipment_type = 'sniper' WHERE LOWER(name) LIKE '%sniper%';
UPDATE member_equipment SET equipment_type = 'pistol' WHERE LOWER(description) LIKE '%pistol%';
UPDATE member_equipment SET equipment_type = 'rifle' WHERE LOWER(description) LIKE '%rifle%';
UPDATE member_equipment SET equipment_type = 'shotgun' WHERE LOWER(description) LIKE '%shotgun%';
UPDATE member_equipment SET equipment_type = 'sniper' WHERE LOWER(description) LIKE '%sniper%';
