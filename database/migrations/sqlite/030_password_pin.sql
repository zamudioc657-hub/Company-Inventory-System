-- 030: a user's own password, sealed so it can be shown back to that user after their 4-digit PIN.
-- Kept apart from users so ordinary user queries and the Recycle Bin never carry it.
CREATE TABLE user_secrets (
    user_id      INTEGER PRIMARY KEY REFERENCES users(id) ON DELETE CASCADE,
    password_enc TEXT,
    pin_hash     TEXT,
    pin_failures INTEGER NOT NULL DEFAULT 0
);
