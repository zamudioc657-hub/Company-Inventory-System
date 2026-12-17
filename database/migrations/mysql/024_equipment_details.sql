-- 024: more details of equipment. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE member_equipment ADD COLUMN caliber VARCHAR(30) NULL;
ALTER TABLE member_equipment ADD COLUMN notes VARCHAR(255) NULL;
ALTER TABLE rental_assets ADD COLUMN caliber VARCHAR(30) NULL;
