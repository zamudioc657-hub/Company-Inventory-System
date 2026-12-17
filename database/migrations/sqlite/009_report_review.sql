-- 009: review of submitted reports. result_seen = 0 is the "you have a new result" notice for the staff member.
ALTER TABLE staff_reports ADD COLUMN reviewed_by INTEGER REFERENCES users(id);
ALTER TABLE staff_reports ADD COLUMN reviewed_at TEXT;
ALTER TABLE staff_reports ADD COLUMN review_reason TEXT;
ALTER TABLE staff_reports ADD COLUMN result_seen INTEGER NOT NULL DEFAULT 1;
ALTER TABLE staff_reports ADD COLUMN replaces_id INTEGER REFERENCES staff_reports(id);
