-- 018: group chats made by users, and pinned messages. The "Everyone" chat stays (recipient and group both empty).
CREATE TABLE chat_groups (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    name       TEXT NOT NULL,
    photo      TEXT,
    created_by INTEGER NOT NULL REFERENCES users(id),
    created_at TEXT NOT NULL
);
CREATE TABLE chat_group_members (
    group_id INTEGER NOT NULL REFERENCES chat_groups(id) ON DELETE CASCADE,
    user_id  INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    PRIMARY KEY (group_id, user_id)
);
ALTER TABLE chat_messages ADD COLUMN group_id INTEGER REFERENCES chat_groups(id);
CREATE INDEX idx_chat_group ON chat_messages(group_id, id);
CREATE TABLE chat_pins (
    message_id INTEGER PRIMARY KEY REFERENCES chat_messages(id) ON DELETE CASCADE,
    pinned_by  INTEGER NOT NULL REFERENCES users(id),
    pinned_at  TEXT NOT NULL
);
