-- 019: reply, forward and removal of chat messages. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE chat_messages
    ADD COLUMN reply_to BIGINT UNSIGNED NULL,
    ADD COLUMN forwarded TINYINT NOT NULL DEFAULT 0,
    ADD COLUMN removed_at DATETIME NULL,
    ADD CONSTRAINT fk_cm_reply FOREIGN KEY (reply_to) REFERENCES chat_messages(id);
CREATE TABLE chat_hidden (
    message_id BIGINT UNSIGNED NOT NULL,
    user_id    INT UNSIGNED NOT NULL,
    PRIMARY KEY (message_id, user_id),
    CONSTRAINT fk_hid_message FOREIGN KEY (message_id) REFERENCES chat_messages(id) ON DELETE CASCADE,
    CONSTRAINT fk_hid_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
