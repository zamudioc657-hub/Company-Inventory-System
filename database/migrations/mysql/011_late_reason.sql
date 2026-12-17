-- 011: why a report was submitted after its sales date.
ALTER TABLE staff_reports ADD COLUMN late_reason VARCHAR(255) NULL;
