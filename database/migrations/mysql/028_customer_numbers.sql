-- 028: every customer (member, regular or walk-in) uses one number format, CUS-00001 upwards, in the order
-- they were registered. NOT YET RUN on a MySQL/MariaDB server.
UPDATE members m
JOIN (SELECT a.id, COUNT(*) AS rn FROM members a JOIN members b ON b.id <= a.id GROUP BY a.id) x ON x.id = m.id
SET m.member_no = CONCAT('CUS-', LPAD(x.rn, 5, '0'));