-- 036: per-user notification history and ordered administrative lists.
CREATE INDEX idx_notifications_history ON notifications(user_id, id);
CREATE INDEX idx_notifications_ref ON notifications(user_id, ref_key);
CREATE INDEX idx_members_type_name ON members(customer_type, full_name, id);
CREATE INDEX idx_suppliers_status_name ON suppliers(status, name, id);
