-- 008: daily sales report files submitted by staff. Approval and rejection are used by level 5.3.
CREATE TABLE staff_reports (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id      INTEGER NOT NULL REFERENCES users(id),
    report_date  TEXT NOT NULL,
    file_name    TEXT NOT NULL UNIQUE,
    file_type    TEXT NOT NULL CHECK (file_type IN ('pdf', 'xlsx', 'csv', 'png', 'jpg')),
    file_size    INTEGER NOT NULL CHECK (file_size > 0),
    file_hash    TEXT NOT NULL,
    note         TEXT,
    status       TEXT NOT NULL DEFAULT 'submitted' CHECK (status IN ('submitted', 'approved', 'rejected')),
    submitted_at TEXT NOT NULL,
    UNIQUE (user_id, report_date, file_hash)
);
CREATE INDEX idx_staff_reports_date ON staff_reports(report_date);

INSERT INTO permissions (code, module, description) VALUES
    ('reports.submit', 'Reports', 'Upload and submit daily sales reports'),
    ('reports.review', 'Reports', 'See and download the reports submitted by staff');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'reports.submit'
    WHERE r.code IN ('staff', 'admin', 'super_admin');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'reports.review'
    WHERE r.code IN ('admin', 'super_admin');
