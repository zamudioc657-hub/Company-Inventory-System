-- 011: why a report was submitted after its sales date. NOT YET RUN on MySQL/MariaDB.
ALTER TABLE staff_reports ADD COLUMN late_reason VARCHAR(255) NULL;
