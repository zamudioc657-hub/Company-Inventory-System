-- 018: group chats and pinned messages. NOT YET RUN on a MySQL/MariaDB server.
CREATE TABLE chat_groups (
    id         INT UNSIGNED NOT NULL AUTO_INCREMENT,
    name       VARCHAR(60) NOT NULL,
    photo      VARCHAR(255) NULL,
    created_by INT UNSIGNED NOT NULL,
    created_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    CONSTRAINT fk_cg_user FOREIGN KEY (created_by) REFERENCES users(id)
) ENGINE=InnoDB;
CREATE TABLE chat_group_members (
    group_id INT UNSIGNED NOT NULL,
    user_id  INT UNSIGNED NOT NULL,
    PRIMARY KEY (group_id, user_id),
    CONSTRAINT fk_cgm_group FOREIGN KEY (group_id) REFERENCES chat_groups(id) ON DELETE CASCADE,
    CONSTRAINT fk_cgm_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
ALTER TABLE chat_messages
    ADD COLUMN group_id INT UNSIGNED NULL,
    ADD KEY idx_chat_group (group_id, id),
    ADD CONSTRAINT fk_cm_group FOREIGN KEY (group_id) REFERENCES chat_groups(id);
-- group conversations are stored as negative numbers
ALTER TABLE chat_reads MODIFY peer_id INT NOT NULL;
ALTER TABLE chat_prefs MODIFY peer_id INT NOT NULL;
CREATE TABLE chat_pins (
    message_id BIGINT UNSIGNED NOT NULL PRIMARY KEY,
    pinned_by  INT UNSIGNED NOT NULL,
    pinned_at  DATETIME NOT NULL,
    CONSTRAINT fk_pin_message FOREIGN KEY (message_id) REFERENCES chat_messages(id) ON DELETE CASCADE,
    CONSTRAINT fk_pin_user FOREIGN KEY (pinned_by) REFERENCES users(id)
) ENGINE=InnoDB;
