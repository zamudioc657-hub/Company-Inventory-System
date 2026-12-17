-- 015: seen time, several chat pictures, sign-in log. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE chat_reads ADD COLUMN read_at DATETIME NULL;

CREATE TABLE chat_images (
    message_id BIGINT UNSIGNED NOT NULL,
    position   INT NOT NULL,
    file_name  VARCHAR(80) NOT NULL,
    PRIMARY KEY (message_id, position),
    CONSTRAINT fk_ci_message FOREIGN KEY (message_id) REFERENCES chat_messages(id) ON DELETE CASCADE
) ENGINE=InnoDB;
INSERT INTO chat_images (message_id, position, file_name)
    SELECT id, 0, image FROM chat_messages WHERE image IS NOT NULL AND image <> '';

CREATE TABLE sign_in_log (
    id      BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    user_id INT UNSIGNED NOT NULL,
    event   VARCHAR(4) NOT NULL,
    at      DATETIME NOT NULL,
    PRIMARY KEY (id),
    KEY idx_sign_in_log_user (user_id, at),
    CONSTRAINT fk_log_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE,
    CONSTRAINT chk_log_event CHECK (event IN ('in', 'out'))
) ENGINE=InnoDB;

INSERT INTO permissions (code, module, description) VALUES
    ('users.records', 'Users', 'See account records and sign-in attendance of every user');
INSERT INTO role_permissions (role_id, permission_id)
    SELECT r.id, p.id FROM roles r JOIN permissions p ON p.code = 'users.records' WHERE r.code = 'super_admin';
