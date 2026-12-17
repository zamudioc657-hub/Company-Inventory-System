-- El Paso Firing Range - Inventory System
-- SQLite schema for the local DEMO database (the real database is MySQL/MariaDB,
-- see database/mysql). Table and column names are the same on both.

CREATE TABLE roles (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    code        TEXT NOT NULL UNIQUE,
    name        TEXT NOT NULL,
    description TEXT
);

CREATE TABLE permissions (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    code        TEXT NOT NULL UNIQUE,
    module      TEXT NOT NULL,
    description TEXT NOT NULL
);

CREATE TABLE role_permissions (
    role_id       INTEGER NOT NULL REFERENCES roles(id) ON DELETE CASCADE,
    permission_id INTEGER NOT NULL REFERENCES permissions(id) ON DELETE CASCADE,
    PRIMARY KEY (role_id, permission_id)
);

CREATE TABLE users (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    username      TEXT NOT NULL UNIQUE,
    full_name     TEXT NOT NULL,
    email         TEXT,
    password_hash TEXT NOT NULL,
    role_id       INTEGER NOT NULL REFERENCES roles(id),
    status        TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'disabled')),
    created_at    TEXT NOT NULL,
    last_login    TEXT
);
CREATE INDEX idx_users_role ON users(role_id);

CREATE TABLE categories (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    name        TEXT NOT NULL UNIQUE,
    description TEXT,
    created_at  TEXT NOT NULL
);

CREATE TABLE suppliers (
    id             INTEGER PRIMARY KEY AUTOINCREMENT,
    name           TEXT NOT NULL UNIQUE,
    contact_person TEXT,
    phone          TEXT,
    email          TEXT,
    address        TEXT,
    status         TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'inactive')),
    registered_at  TEXT NOT NULL
);

CREATE TABLE products (
    id             INTEGER PRIMARY KEY AUTOINCREMENT,
    sku            TEXT NOT NULL UNIQUE,
    name           TEXT NOT NULL,
    category_id    INTEGER NOT NULL REFERENCES categories(id),
    supplier_id    INTEGER REFERENCES suppliers(id) ON DELETE SET NULL,
    description    TEXT,
    image          TEXT,
    purchase_price REAL NOT NULL DEFAULT 0 CHECK (purchase_price >= 0),
    selling_price  REAL NOT NULL DEFAULT 0 CHECK (selling_price >= 0),
    quantity       INTEGER NOT NULL DEFAULT 0 CHECK (quantity >= 0),
    min_stock      INTEGER NOT NULL DEFAULT 0 CHECK (min_stock >= 0),
    unit           TEXT NOT NULL DEFAULT 'pc',
    status         TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'archived')),
    created_at     TEXT NOT NULL,
    updated_at     TEXT NOT NULL
);
CREATE INDEX idx_products_category ON products(category_id);
CREATE INDEX idx_products_supplier ON products(supplier_id);
CREATE INDEX idx_products_name ON products(name);
CREATE INDEX idx_products_status ON products(status);

CREATE TABLE inventory_movements (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    product_id      INTEGER NOT NULL REFERENCES products(id),
    user_id         INTEGER NOT NULL REFERENCES users(id),
    movement_type   TEXT NOT NULL CHECK (movement_type IN ('initial', 'restock', 'adjustment', 'sale', 'void_return')),
    quantity_change INTEGER NOT NULL,
    quantity_after  INTEGER NOT NULL,
    reason          TEXT,
    reference       TEXT,
    created_at      TEXT NOT NULL
);
CREATE INDEX idx_movements_product ON inventory_movements(product_id, created_at);
CREATE INDEX idx_movements_user ON inventory_movements(user_id);

CREATE TABLE sales (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    transaction_no  TEXT NOT NULL UNIQUE,
    user_id         INTEGER NOT NULL REFERENCES users(id),
    payment_method  TEXT NOT NULL CHECK (payment_method IN ('Cash', 'Card', 'Other')),
    total_amount    REAL NOT NULL CHECK (total_amount >= 0),
    amount_received REAL NOT NULL CHECK (amount_received >= 0),
    change_amount   REAL NOT NULL DEFAULT 0 CHECK (change_amount >= 0),
    status          TEXT NOT NULL DEFAULT 'completed' CHECK (status IN ('completed', 'voided')),
    notes           TEXT,
    void_reason     TEXT,
    voided_by       INTEGER REFERENCES users(id),
    voided_at       TEXT,
    created_at      TEXT NOT NULL
);
CREATE INDEX idx_sales_created ON sales(created_at);
CREATE INDEX idx_sales_user ON sales(user_id);

CREATE TABLE sale_items (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    sale_id     INTEGER NOT NULL REFERENCES sales(id) ON DELETE CASCADE,
    product_id  INTEGER NOT NULL REFERENCES products(id),
    product_sku TEXT NOT NULL,
    product_name TEXT NOT NULL,
    quantity    INTEGER NOT NULL CHECK (quantity > 0),
    unit_price  REAL NOT NULL CHECK (unit_price >= 0),
    subtotal    REAL NOT NULL CHECK (subtotal >= 0)
);
CREATE INDEX idx_sale_items_sale ON sale_items(sale_id);
CREATE INDEX idx_sale_items_product ON sale_items(product_id);

CREATE TABLE receipts (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    sale_id    INTEGER NOT NULL UNIQUE REFERENCES sales(id) ON DELETE CASCADE,
    receipt_no TEXT NOT NULL UNIQUE,
    created_at TEXT NOT NULL
);

CREATE TABLE system_settings (
    setting_key   TEXT PRIMARY KEY,
    setting_value TEXT NOT NULL DEFAULT '',
    updated_at    TEXT
);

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
