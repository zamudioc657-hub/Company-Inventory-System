-- 028: every customer (member, regular or walk-in) uses one number format, CUS-00001 upwards, in the order
-- they were registered. The number no longer changes when the customer type changes.
UPDATE members SET member_no = printf('CUS-%05d', (SELECT COUNT(*) FROM members m2 WHERE m2.id <= members.id));