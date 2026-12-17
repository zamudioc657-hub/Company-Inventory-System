-- 027: a customer can be registered as a regular customer straight away. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE members ADD COLUMN regular_flag TINYINT NOT NULL DEFAULT 0;
