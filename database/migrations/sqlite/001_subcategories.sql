-- 001: inventory type on categories, subcategories, and the product -> subcategory link.
-- Additive only: existing categories and products keep working (type = general, no subcategory).

ALTER TABLE categories ADD COLUMN inventory_type TEXT NOT NULL DEFAULT 'general';

CREATE TABLE subcategories (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    category_id INTEGER NOT NULL REFERENCES categories(id),
    name        TEXT NOT NULL,
    description TEXT,
    created_at  TEXT NOT NULL,
    UNIQUE (category_id, name)
);
CREATE INDEX idx_subcategories_category ON subcategories(category_id);

ALTER TABLE products ADD COLUMN subcategory_id INTEGER REFERENCES subcategories(id);
CREATE INDEX idx_products_subcategory ON products(subcategory_id);
