-- 012: internal chat. recipient_id NULL = the "Everyone" channel. chat_reads holds how far each user has read
-- each conversation (peer_id 0 = Everyone).
CREATE TABLE chat_messages (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    sender_id    INTEGER NOT NULL REFERENCES users(id),
    recipient_id INTEGER REFERENCES users(id),
    body         TEXT NOT NULL,
    created_at   TEXT NOT NULL
);
CREATE INDEX idx_chat_pair ON chat_messages(recipient_id, sender_id, id);
CREATE TABLE chat_reads (
    user_id      INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    peer_id      INTEGER NOT NULL,
    last_read_id INTEGER NOT NULL,
    PRIMARY KEY (user_id, peer_id)
);
INSERT INTO permissions (code, module, description) VALUES ('chat.use', 'Chat', 'Send and read internal chat messages');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'chat.use'
    WHERE r.code IN ('staff', 'admin', 'super_admin');
