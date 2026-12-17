-- 015: when a message was seen, several pictures per message, and a sign-in log for attendance.
ALTER TABLE chat_reads ADD COLUMN read_at TEXT;

CREATE TABLE chat_images (
    message_id INTEGER NOT NULL REFERENCES chat_messages(id) ON DELETE CASCADE,
    position   INTEGER NOT NULL,
    file_name  TEXT NOT NULL,
    PRIMARY KEY (message_id, position)
);
INSERT INTO chat_images (message_id, position, file_name)
    SELECT id, 0, image FROM chat_messages WHERE image IS NOT NULL AND image <> '';

CREATE TABLE sign_in_log (
    id      INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    event   TEXT NOT NULL CHECK (event IN ('in', 'out')),
    at      TEXT NOT NULL
);
CREATE INDEX idx_sign_in_log_user ON sign_in_log(user_id, at);

INSERT INTO permissions (code, module, description) VALUES
    ('users.records', 'Users', 'See account records and sign-in attendance of every user');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'users.records' WHERE r.code = 'super_admin';
