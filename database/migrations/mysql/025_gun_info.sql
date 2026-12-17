-- 025: gun info of a customer's own equipment.
ALTER TABLE member_equipment ADD COLUMN model VARCHAR(80) NULL;
ALTER TABLE member_equipment ADD COLUMN ltopf_expiry DATE NULL;
ALTER TABLE member_equipment ADD COLUMN ltopf_control_no VARCHAR(40) NULL;
