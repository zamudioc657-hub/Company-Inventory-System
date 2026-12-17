-- 004: services, company rental equipment, member-owned equipment, non-stock sale lines, rentals.
-- Additive only. sale_items stays the list of stocked company products, so product sales
-- figures and stock never include anything from sale_lines.

CREATE TABLE services (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    name        TEXT NOT NULL UNIQUE,
    price       REAL NOT NULL CHECK (price >= 0),
    status      TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'inactive')),
    created_at  TEXT NOT NULL
);

CREATE TABLE rental_assets (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    asset_code  TEXT NOT NULL UNIQUE,
    name        TEXT NOT NULL,
    rate        REAL NOT NULL CHECK (rate >= 0),
    status      TEXT NOT NULL DEFAULT 'active' CHECK (status IN ('active', 'maintenance', 'retired')),
    created_at  TEXT NOT NULL
);

CREATE TABLE member_equipment (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    member_id   INTEGER NOT NULL REFERENCES members(id) ON DELETE CASCADE,
    description TEXT NOT NULL,
    serial_no   TEXT,
    created_at  TEXT NOT NULL
);
CREATE INDEX idx_member_equipment_member ON member_equipment(member_id);

CREATE TABLE sale_lines (
    id                  INTEGER PRIMARY KEY AUTOINCREMENT,
    sale_id             INTEGER NOT NULL REFERENCES sales(id) ON DELETE CASCADE,
    line_type           TEXT NOT NULL CHECK (line_type IN ('service', 'rental', 'member_owned')),
    service_id          INTEGER REFERENCES services(id),
    rental_asset_id     INTEGER REFERENCES rental_assets(id),
    member_equipment_id INTEGER REFERENCES member_equipment(id),
    name                TEXT NOT NULL,
    quantity            INTEGER NOT NULL CHECK (quantity > 0),
    unit_price          REAL NOT NULL CHECK (unit_price >= 0),
    subtotal            REAL NOT NULL CHECK (subtotal >= 0)
);
CREATE INDEX idx_sale_lines_sale ON sale_lines(sale_id);

CREATE TABLE rentals (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    asset_id     INTEGER NOT NULL REFERENCES rental_assets(id),
    sale_id      INTEGER NOT NULL REFERENCES sales(id),
    member_id    INTEGER NOT NULL REFERENCES members(id),
    started_at   TEXT NOT NULL,
    due_at       TEXT NOT NULL,
    returned_at  TEXT,
    returned_by  INTEGER REFERENCES users(id),
    return_notes TEXT,
    status       TEXT NOT NULL DEFAULT 'out' CHECK (status IN ('out', 'returned', 'cancelled'))
);
CREATE INDEX idx_rentals_asset ON rentals(asset_id, status);
CREATE INDEX idx_rentals_member ON rentals(member_id);
