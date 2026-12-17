-- 027: a customer can be registered as a regular customer straight away (e.g. promised to keep coming). Additive only.
ALTER TABLE members ADD COLUMN regular_flag INTEGER NOT NULL DEFAULT 0;
