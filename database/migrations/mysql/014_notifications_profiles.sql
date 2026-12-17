-- 014: notifications, chat list options, profile description. NOT YET RUN on a MySQL/MariaDB server.
CREATE TABLE notifications (
    id         BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    user_id    INT UNSIGNED NOT NULL,
    kind       VARCHAR(30) NOT NULL,
    title      VARCHAR(255) NOT NULL,
    link       VARCHAR(120) NOT NULL,
    ref_key    VARCHAR(60) NULL,
    created_at DATETIME NOT NULL,
    read_at    DATETIME NULL,
    PRIMARY KEY (id),
    KEY idx_notifications_user (user_id, read_at),
    CONSTRAINT fk_n_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
CREATE TABLE chat_prefs (
    user_id       INT UNSIGNED NOT NULL,
    peer_id       INT UNSIGNED NOT NULL,
    pinned        TINYINT NOT NULL DEFAULT 0,
    marked_unread TINYINT NOT NULL DEFAULT 0,
    PRIMARY KEY (user_id, peer_id),
    CONSTRAINT fk_cp_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
ALTER TABLE users ADD COLUMN description VARCHAR(500) NULL;
