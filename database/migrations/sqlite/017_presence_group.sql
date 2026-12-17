-- 017: online status, system lines in chat, and who was removed from the group chat (everyone else is in it).
ALTER TABLE users ADD COLUMN last_seen TEXT;
ALTER TABLE users ADD COLUMN signed_out INTEGER NOT NULL DEFAULT 0;
ALTER TABLE chat_messages ADD COLUMN is_system INTEGER NOT NULL DEFAULT 0;
CREATE TABLE chat_group_removed (
    user_id INTEGER PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE
);
UPDATE chat_messages SET is_system = 1, body = SUBSTR(body, 2, LENGTH(body) - 2)
    WHERE body LIKE '(changed the group %)' OR body LIKE '(removed the group photo)'
       OR body LIKE '(set the nickname of %)' OR body LIKE '(removed the nickname of %)';
