-- 013: message editing and pictures, and a profile picture for user accounts.
ALTER TABLE chat_messages ADD COLUMN image TEXT;
ALTER TABLE chat_messages ADD COLUMN edited_at TEXT;
ALTER TABLE chat_messages ADD COLUMN edit_count INTEGER NOT NULL DEFAULT 0;
ALTER TABLE users ADD COLUMN photo TEXT;
