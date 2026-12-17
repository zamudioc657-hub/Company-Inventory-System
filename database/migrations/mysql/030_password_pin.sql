-- 030: a user's own password, sealed so it can be shown back to that user after their 4-digit PIN.
-- NOT YET RUN on a MySQL/MariaDB server.
CREATE TABLE user_secrets (
    user_id      INT UNSIGNED NOT NULL PRIMARY KEY,
    password_enc VARCHAR(600) NULL,
    pin_hash     VARCHAR(200) NULL,
    pin_failures INT NOT NULL DEFAULT 0,
    CONSTRAINT fk_secret_user FOREIGN KEY (user_id) REFERENCES users(id) ON DELETE CASCADE
) ENGINE=InnoDB;
