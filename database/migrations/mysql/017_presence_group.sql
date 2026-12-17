-- 017: online status, system chat lines, group removals. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE users ADD COLUMN last_seen DATETIME NULL, ADD COLUMN signed_out TINYINT NOT NULL DEFAULT 0;
ALTER TABLE chat_messages ADD COLUMN is_system TINYINT NOT NULL DEFAULT 0;
CREATE TABLE chat_group_removed (
    user_id INT UNSIGNED NOT NULL PRIMARY KEY,
    CONSTRAINT fk_cgr_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
UPDATE chat_messages SET is_system = 1, body = SUBSTR(body, 2, LENGTH(body) - 2)
    WHERE body LIKE '(changed the group %)' OR body LIKE '(removed the group photo)'
       OR body LIKE '(set the nickname of %)' OR body LIKE '(removed the nickname of %)';
