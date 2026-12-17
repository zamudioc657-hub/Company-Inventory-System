-- 014: stored notifications, per-user chat list options, and a profile description.
CREATE TABLE notifications (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id    INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    kind       TEXT NOT NULL,
    title      TEXT NOT NULL,
    link       TEXT NOT NULL,
    ref_key    TEXT,
    created_at TEXT NOT NULL,
    read_at    TEXT
);
CREATE INDEX idx_notifications_user ON notifications(user_id, read_at);
CREATE TABLE chat_prefs (
    user_id       INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    peer_id       INTEGER NOT NULL,
    pinned        INTEGER NOT NULL DEFAULT 0,
    marked_unread INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (user_id, peer_id)
);
ALTER TABLE users ADD COLUMN description TEXT;
