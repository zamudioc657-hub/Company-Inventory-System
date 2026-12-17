-- 001: inventory type on categories, subcategories, and the product -> subcategory link.
-- Additive only: existing categories and products keep working (type = general, no subcategory).
-- NOT YET RUN on a MySQL/MariaDB server.

ALTER TABLE categories
    ADD COLUMN inventory_type VARCHAR(20) NOT NULL DEFAULT 'general' AFTER description;

CREATE TABLE subcategories (
    id          INT UNSIGNED NOT NULL AUTO_INCREMENT,
    category_id INT UNSIGNED NOT NULL,
    name        VARCHAR(80)  NOT NULL,
    description VARCHAR(255) NULL,
    created_at  DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_subcategories_name (category_id, name),
    CONSTRAINT fk_subcategories_category FOREIGN KEY (category_id) REFERENCES categories(id)
) ENGINE=InnoDB;

ALTER TABLE products
    ADD COLUMN subcategory_id INT UNSIGNED NULL AFTER category_id,
    ADD KEY idx_products_subcategory (subcategory_id),
    ADD CONSTRAINT fk_products_subcategory FOREIGN KEY (subcategory_id) REFERENCES subcategories(id);
