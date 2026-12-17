-- 031: why a member became a regular customer again, and who did it (admin or super admin, confirmed by PIN).
-- No foreign keys on purpose: the record must outlive a deleted member or user.
CREATE TABLE customer_type_log (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    member_id  INTEGER NOT NULL,
    from_type  TEXT NOT NULL,
    to_type    TEXT NOT NULL,
    reason     TEXT NOT NULL,
    changed_by INTEGER NOT NULL,
    changed_at TEXT NOT NULL
);
CREATE INDEX idx_customer_type_log_member ON customer_type_log(member_id);