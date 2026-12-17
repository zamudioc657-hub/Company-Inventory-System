-- 016: nicknames per conversation. conv_key is 'group' or '<smaller user id>-<larger user id>'.
CREATE TABLE chat_nicknames (
    conv_key TEXT NOT NULL,
    user_id  INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    nickname TEXT NOT NULL,
    PRIMARY KEY (conv_key, user_id)
);
