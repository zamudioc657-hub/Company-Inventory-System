-- 025: gun info of a customer's own equipment: model, LTOPF expiry date and LTOPF control number. Additive only.
ALTER TABLE member_equipment ADD COLUMN model TEXT;
ALTER TABLE member_equipment ADD COLUMN ltopf_expiry TEXT;
ALTER TABLE member_equipment ADD COLUMN ltopf_control_no TEXT;
