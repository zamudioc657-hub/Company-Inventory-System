CREATE TABLE IF NOT EXISTS admin_audit (
    id INTEGER PRIMARY KEY,
    actor_id BIGINT NOT NULL,
    action VARCHAR(180) NOT NULL,
    recorded_at VARCHAR(19) NOT NULL
);
