-- 016: nicknames per conversation. NOT YET RUN on a MySQL/MariaDB server.
CREATE TABLE chat_nicknames (
    conv_key VARCHAR(30) NOT NULL,
    user_id  INT UNSIGNED NOT NULL,
    nickname VARCHAR(40) NOT NULL,
    PRIMARY KEY (conv_key, user_id),
    CONSTRAINT fk_cn_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
