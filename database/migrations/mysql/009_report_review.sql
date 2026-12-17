-- 009: review of submitted reports. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE staff_reports
    ADD COLUMN reviewed_by INT UNSIGNED NULL,
    ADD COLUMN reviewed_at DATETIME NULL,
    ADD COLUMN review_reason VARCHAR(255) NULL,
    ADD COLUMN result_seen TINYINT NOT NULL DEFAULT 1,
    ADD COLUMN replaces_id INT UNSIGNED NULL,
    ADD CONSTRAINT fk_sr_reviewer FOREIGN KEY (reviewed_by) REFERENCES users(id),
    ADD CONSTRAINT fk_sr_replaces FOREIGN KEY (replaces_id) REFERENCES staff_reports(id);
