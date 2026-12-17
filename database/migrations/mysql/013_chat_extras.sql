-- 013: message editing and pictures, profile pictures.
ALTER TABLE chat_messages
    ADD COLUMN image VARCHAR(80) NULL,
    ADD COLUMN edited_at DATETIME NULL,
    ADD COLUMN edit_count INT NOT NULL DEFAULT 0;
ALTER TABLE users ADD COLUMN photo VARCHAR(255) NULL;
