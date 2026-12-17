-- NOT YET RUN on a MySQL/MariaDB server.
-- 012: internal chat. recipient_id NULL = the "Everyone" channel. chat_reads holds how far each user has read
-- each conversation (peer_id 0 = Everyone).
CREATE TABLE chat_messages (
    id           BIGINT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
    sender_id    INT UNSIGNED NOT NULL REFERENCES users(id),
    recipient_id INT UNSIGNED NULL REFERENCES users(id),
    body         VARCHAR(1000) NOT NULL,
    created_at   DATETIME NOT NULL
);
CREATE INDEX idx_chat_pair ON chat_messages(recipient_id, sender_id, id);
CREATE TABLE chat_reads (
    user_id      INT UNSIGNED NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    peer_id      INT UNSIGNED NOT NULL,
    last_read_id BIGINT UNSIGNED NOT NULL,
    PRIMARY KEY (user_id, peer_id)
);
INSERT INTO permissions (code, module, description) VALUES ('chat.use', 'Chat', 'Send and read internal chat messages');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'chat.use'
    WHERE r.code IN ('staff', 'admin', 'super_admin');
