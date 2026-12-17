-- 029: let the recycle bin hold services, rental equipment and customer equipment. NOT YET RUN on a MySQL/MariaDB server.
ALTER TABLE recycle_bin DROP CONSTRAINT chk_recycle_entity;
ALTER TABLE recycle_bin ADD CONSTRAINT chk_recycle_entity CHECK (entity IN ('category', 'subcategory', 'supplier', 'product', 'member', 'user', 'service', 'rental_asset', 'customer_equipment'));