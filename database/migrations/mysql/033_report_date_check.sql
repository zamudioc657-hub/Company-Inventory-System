-- 033: whether the date written inside a submitted report file matched the Sales date chosen on the form.
-- 'matched' = the file states a date and it is the same; 'unchecked' = the file type or layout does not allow reading a date.
-- A file whose date differs is refused when it is submitted, so no such value is stored.
-- NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE staff_reports ADD COLUMN date_check VARCHAR(12) NOT NULL DEFAULT 'unchecked';
