-- El Paso Firing Range - Inventory System
-- MySQL / MariaDB schema.  Import with HeidiSQL:  File > Run SQL file...
-- Run this file first, then 02_sample_data.sql (optional, demo data only).

CREATE DATABASE IF NOT EXISTS epfr_inventory
    CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;
USE epfr_inventory;

SET FOREIGN_KEY_CHECKS = 0;
DROP TABLE IF EXISTS receipts, sale_items, sales, inventory_movements, products, suppliers,
                     categories, system_settings, role_permissions, permissions, users, roles;
SET FOREIGN_KEY_CHECKS = 1;

CREATE TABLE roles (
    id          INT UNSIGNED NOT NULL AUTO_INCREMENT,
    code        VARCHAR(30)  NOT NULL,
    name        VARCHAR(60)  NOT NULL,
    description VARCHAR(255) NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_roles_code (code)
) ENGINE=InnoDB;

CREATE TABLE permissions (
    id          INT UNSIGNED NOT NULL AUTO_INCREMENT,
    code        VARCHAR(60)  NOT NULL,
    module      VARCHAR(40)  NOT NULL,
    description VARCHAR(255) NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_permissions_code (code)
) ENGINE=InnoDB;

CREATE TABLE role_permissions (
    role_id       INT UNSIGNED NOT NULL,
    permission_id INT UNSIGNED NOT NULL,
    PRIMARY KEY (role_id, permission_id),
    CONSTRAINT fk_rp_role FOREIGN KEY (role_id) REFERENCES roles(id) ON DELETE CASCADE,
    CONSTRAINT fk_rp_permission FOREIGN KEY (permission_id) REFERENCES permissions(id) ON DELETE CASCADE
) ENGINE=InnoDB;

CREATE TABLE users (
    id            INT UNSIGNED NOT NULL AUTO_INCREMENT,
    username      VARCHAR(40)  NOT NULL,
    full_name     VARCHAR(100) NOT NULL,
    email         VARCHAR(120) NULL,
    password_hash VARCHAR(255) NOT NULL,
    role_id       INT UNSIGNED NOT NULL,
    status        ENUM('active','disabled') NOT NULL DEFAULT 'active',
    created_at    DATETIME NOT NULL,
    last_login    DATETIME NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_users_username (username),
    KEY idx_users_role (role_id),
    CONSTRAINT fk_users_role FOREIGN KEY (role_id) REFERENCES roles(id)
) ENGINE=InnoDB;

CREATE TABLE categories (
    id          INT UNSIGNED NOT NULL AUTO_INCREMENT,
    name        VARCHAR(80)  NOT NULL,
    description VARCHAR(255) NULL,
    created_at  DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_categories_name (name)
) ENGINE=InnoDB;

CREATE TABLE suppliers (
    id             INT UNSIGNED NOT NULL AUTO_INCREMENT,
    name           VARCHAR(120) NOT NULL,
    contact_person VARCHAR(100) NULL,
    phone          VARCHAR(40)  NULL,
    email          VARCHAR(120) NULL,
    address        VARCHAR(255) NULL,
    status         ENUM('active','inactive') NOT NULL DEFAULT 'active',
    registered_at  DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_suppliers_name (name)
) ENGINE=InnoDB;

CREATE TABLE products (
    id             INT UNSIGNED NOT NULL AUTO_INCREMENT,
    sku            VARCHAR(40)  NOT NULL,
    name           VARCHAR(150) NOT NULL,
    category_id    INT UNSIGNED NOT NULL,
    supplier_id    INT UNSIGNED NULL,
    description    TEXT NULL,
    image          VARCHAR(255) NULL,
    purchase_price DECIMAL(12,2) NOT NULL DEFAULT 0.00,
    selling_price  DECIMAL(12,2) NOT NULL DEFAULT 0.00,
    quantity       INT NOT NULL DEFAULT 0,
    min_stock      INT NOT NULL DEFAULT 0,
    unit           VARCHAR(20)  NOT NULL DEFAULT 'pc',
    status         ENUM('active','archived') NOT NULL DEFAULT 'active',
    created_at     DATETIME NOT NULL,
    updated_at     DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_products_sku (sku),
    KEY idx_products_category (category_id),
    KEY idx_products_supplier (supplier_id),
    KEY idx_products_name (name),
    KEY idx_products_status (status),
    CONSTRAINT fk_products_category FOREIGN KEY (category_id) REFERENCES categories(id),
    CONSTRAINT fk_products_supplier FOREIGN KEY (supplier_id) REFERENCES suppliers(id) ON DELETE SET NULL,
    CONSTRAINT chk_products_prices CHECK (purchase_price >= 0 AND selling_price >= 0),
    CONSTRAINT chk_products_qty CHECK (quantity >= 0 AND min_stock >= 0)
) ENGINE=InnoDB;

CREATE TABLE inventory_movements (
    id              BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    product_id      INT UNSIGNED NOT NULL,
    user_id         INT UNSIGNED NOT NULL,
    movement_type   ENUM('initial','restock','adjustment','sale','void_return') NOT NULL,
    quantity_change INT NOT NULL,
    quantity_after  INT NOT NULL,
    reason          VARCHAR(255) NULL,
    reference       VARCHAR(60)  NULL,
    created_at      DATETIME NOT NULL,
    PRIMARY KEY (id),
    KEY idx_movements_product (product_id, created_at),
    KEY idx_movements_user (user_id),
    CONSTRAINT fk_movements_product FOREIGN KEY (product_id) REFERENCES products(id),
    CONSTRAINT fk_movements_user FOREIGN KEY (user_id) REFERENCES users(id)
) ENGINE=InnoDB;

CREATE TABLE sales (
    id              BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    transaction_no  VARCHAR(30)  NOT NULL,
    user_id         INT UNSIGNED NOT NULL,
    payment_method  ENUM('Cash','Card','Other') NOT NULL,
    total_amount    DECIMAL(12,2) NOT NULL,
    amount_received DECIMAL(12,2) NOT NULL,
    change_amount   DECIMAL(12,2) NOT NULL DEFAULT 0.00,
    status          ENUM('completed','voided') NOT NULL DEFAULT 'completed',
    notes           VARCHAR(255) NULL,
    void_reason     VARCHAR(255) NULL,
    voided_by       INT UNSIGNED NULL,
    voided_at       DATETIME NULL,
    created_at      DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_sales_txn (transaction_no),
    KEY idx_sales_created (created_at),
    KEY idx_sales_user (user_id),
    CONSTRAINT fk_sales_user FOREIGN KEY (user_id) REFERENCES users(id),
    CONSTRAINT fk_sales_voided_by FOREIGN KEY (voided_by) REFERENCES users(id),
    CONSTRAINT chk_sales_amounts CHECK (total_amount >= 0 AND amount_received >= 0 AND change_amount >= 0)
) ENGINE=InnoDB;

CREATE TABLE sale_items (
    id           BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    sale_id      BIGINT UNSIGNED NOT NULL,
    product_id   INT UNSIGNED NOT NULL,
    product_sku  VARCHAR(40)  NOT NULL,
    product_name VARCHAR(150) NOT NULL,
    quantity     INT NOT NULL,
    unit_price   DECIMAL(12,2) NOT NULL,
    subtotal     DECIMAL(12,2) NOT NULL,
    PRIMARY KEY (id),
    KEY idx_sale_items_sale (sale_id),
    KEY idx_sale_items_product (product_id),
    CONSTRAINT fk_items_sale FOREIGN KEY (sale_id) REFERENCES sales(id) ON DELETE CASCADE,
    CONSTRAINT fk_items_product FOREIGN KEY (product_id) REFERENCES products(id),
    CONSTRAINT chk_items_values CHECK (quantity > 0 AND unit_price >= 0 AND subtotal >= 0)
) ENGINE=InnoDB;

CREATE TABLE receipts (
    id         BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    sale_id    BIGINT UNSIGNED NOT NULL,
    receipt_no VARCHAR(30) NOT NULL,
    created_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_receipts_sale (sale_id),
    UNIQUE KEY uq_receipts_no (receipt_no),
    CONSTRAINT fk_receipts_sale FOREIGN KEY (sale_id) REFERENCES sales(id) ON DELETE CASCADE
) ENGINE=InnoDB;

CREATE TABLE system_settings (
    setting_key   VARCHAR(60) NOT NULL,
    setting_value VARCHAR(500) NOT NULL DEFAULT '',
    updated_at    DATETIME NULL,
    PRIMARY KEY (setting_key)
) ENGINE=InnoDB;

-- ---------------------------------------------------------------
-- Reference data (roles, permissions, default settings)
-- ---------------------------------------------------------------

INSERT INTO roles (id, code, name, description) VALUES
    (1, 'staff', 'Staff', 'Counter staff: view inventory and process sales'),
    (2, 'admin', 'Admin', 'Manages inventory, suppliers, reports and staff accounts'),
    (3, 'super_admin', 'Super Admin', 'Full access, including users, roles and system settings');

INSERT INTO permissions (code, module, description) VALUES
    ('dashboard.view',    'Dashboard',  'Open the dashboard'),
    ('inventory.view',    'Inventory',  'View products and stock levels'),
    ('inventory.manage',  'Inventory',  'Add, edit, archive and delete products (also shows purchase prices)'),
    ('stock.adjust',      'Inventory',  'Adjust stock quantities'),
    ('categories.view',   'Categories', 'View categories'),
    ('categories.manage', 'Categories', 'Add, edit and delete categories'),
    ('suppliers.view',    'Suppliers',  'View suppliers'),
    ('suppliers.manage',  'Suppliers',  'Add, edit and delete suppliers'),
    ('sales.create',      'Sales',      'Process sales transactions'),
    ('sales.view_own',    'Sales',      'View own transaction history'),
    ('sales.view_all',    'Sales',      'View every transaction'),
    ('sales.void',        'Sales',      'Void completed transactions'),
    ('receipts.print',    'Sales',      'View and print receipts'),
    ('reports.view',      'Reports',    'View reports, analytics and sales figures'),
    ('reports.export',    'Reports',    'Export CSV files and print reports'),
    ('users.view',        'Users',      'View user accounts'),
    ('users.manage',      'Users',      'Create and edit user accounts'),
    ('roles.manage',      'Users',      'Change which permissions each role has'),
    ('settings.manage',   'System',     'Edit company and receipt settings'),
    ('db.manage',         'System',     'View and change database connection settings');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT 1, id FROM permissions WHERE code IN
        ('dashboard.view', 'inventory.view', 'categories.view', 'sales.create', 'sales.view_own', 'receipts.print');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT 2, id FROM permissions WHERE code IN
        ('dashboard.view', 'inventory.view', 'inventory.manage', 'stock.adjust', 'categories.view',
         'categories.manage', 'suppliers.view', 'suppliers.manage', 'sales.create', 'sales.view_own',
         'sales.view_all', 'sales.void', 'receipts.print', 'reports.view', 'reports.export',
         'users.view', 'users.manage');

INSERT INTO role_permissions (role_id, permission_id)
    SELECT 3, id FROM permissions;

INSERT INTO system_settings (setting_key, setting_value) VALUES
    ('company_name',    'El Paso Firing Range'),
    ('company_address', '[Company address - edit in System Settings]'),
    ('company_phone',   '[Phone number]'),
    ('company_email',   '[Email address]'),
    ('company_website', '[Website]'),
    ('tax_id',          '[Tax ID / EIN]'),
    ('currency_symbol', '$'),
    ('receipt_footer',  'Thank you for choosing El Paso Firing Range!'),
    ('receipt_prefix',  'RCP'),
    ('transaction_prefix', 'TXN');
