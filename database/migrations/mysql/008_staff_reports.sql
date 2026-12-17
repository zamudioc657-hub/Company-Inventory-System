-- 008: daily sales report files submitted by staff. NOT YET RUN on a MySQL/MariaDB server.
CREATE TABLE staff_reports (
    id           INT UNSIGNED NOT NULL AUTO_INCREMENT,
    user_id      INT UNSIGNED NOT NULL,
    report_date  VARCHAR(10) NOT NULL,
    file_name    VARCHAR(80) NOT NULL,
    file_type    VARCHAR(10) NOT NULL,
    file_size    INT NOT NULL,
    file_hash    CHAR(64) NOT NULL,
    note         VARCHAR(255) NULL,
    status       VARCHAR(10) NOT NULL DEFAULT 'submitted',
    submitted_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_staff_reports_file (file_name),
    UNIQUE KEY uq_staff_reports_same (user_id, report_date, file_hash),
    KEY idx_staff_reports_date (report_date),
    CONSTRAINT fk_sr_user FOREIGN KEY (user_id) REFERENCES users(id),
    CONSTRAINT chk_sr CHECK (file_size > 0 AND status IN ('submitted', 'approved', 'rejected'))
) ENGINE=InnoDB;

INSERT INTO permissions (code, module, description) VALUES
    ('reports.submit', 'Reports', 'Upload and submit daily sales reports'),
    ('reports.review', 'Reports', 'See and download the reports submitted by staff');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'reports.submit'
    WHERE r.code IN ('staff', 'admin', 'super_admin');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'reports.review'
    WHERE r.code IN ('admin', 'super_admin');
