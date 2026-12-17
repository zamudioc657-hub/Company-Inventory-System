-- 027: a customer can be registered as a regular customer straight away.
ALTER TABLE members ADD COLUMN regular_flag TINYINT NOT NULL DEFAULT 0;
