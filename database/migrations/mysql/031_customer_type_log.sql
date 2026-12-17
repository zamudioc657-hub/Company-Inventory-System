-- 031: why a member became a regular customer again, and who did it (admin or super admin, confirmed by PIN).
-- No foreign keys on purpose: the record must outlive a deleted member or user.
-- NOT YET RUN on a MySQL/MariaDB server.
CREATE TABLE customer_type_log (
    id         INT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
    member_id  INT UNSIGNED NOT NULL,
    from_type  VARCHAR(20) NOT NULL,
    to_type    VARCHAR(20) NOT NULL,
    reason     VARCHAR(200) NOT NULL,
    changed_by INT UNSIGNED NOT NULL,
    changed_at DATETIME NOT NULL,
    INDEX idx_customer_type_log_member (member_id)
) ENGINE=InnoDB;