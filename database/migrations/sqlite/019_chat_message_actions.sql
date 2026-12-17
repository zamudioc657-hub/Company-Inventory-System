-- 019: reply, forward and removal of chat messages. Removing never deletes the record.
ALTER TABLE chat_messages ADD COLUMN reply_to INTEGER REFERENCES chat_messages(id);
ALTER TABLE chat_messages ADD COLUMN forwarded INTEGER NOT NULL DEFAULT 0;
ALTER TABLE chat_messages ADD COLUMN removed_at TEXT;
CREATE TABLE chat_hidden (
    message_id INTEGER NOT NULL REFERENCES chat_messages(id) ON DELETE CASCADE,
    user_id    INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    PRIMARY KEY (message_id, user_id)
);
