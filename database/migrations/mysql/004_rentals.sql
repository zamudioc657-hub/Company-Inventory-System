-- 004: services, company rental equipment, member-owned equipment, non-stock sale lines, rentals.
-- Additive only. NOT YET RUN on a MySQL/MariaDB server.

CREATE TABLE services (
    id         INT UNSIGNED NOT NULL AUTO_INCREMENT,
    name       VARCHAR(120) NOT NULL,
    price      DECIMAL(12,2) NOT NULL,
    status     VARCHAR(10) NOT NULL DEFAULT 'active',
    created_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_services_name (name),
    CONSTRAINT chk_services CHECK (price >= 0 AND status IN ('active', 'inactive'))
) ENGINE=InnoDB;

CREATE TABLE rental_assets (
    id         INT UNSIGNED NOT NULL AUTO_INCREMENT,
    asset_code VARCHAR(40) NOT NULL,
    name       VARCHAR(150) NOT NULL,
    rate       DECIMAL(12,2) NOT NULL,
    status     VARCHAR(20) NOT NULL DEFAULT 'active',
    created_at DATETIME NOT NULL,
    PRIMARY KEY (id),
    UNIQUE KEY uq_rental_assets_code (asset_code),
    CONSTRAINT chk_rental_assets CHECK (rate >= 0 AND status IN ('active', 'maintenance', 'retired'))
) ENGINE=InnoDB;

CREATE TABLE member_equipment (
    id          INT UNSIGNED NOT NULL AUTO_INCREMENT,
    member_id   INT UNSIGNED NOT NULL,
    description VARCHAR(150) NOT NULL,
    serial_no   VARCHAR(60) NULL,
    created_at  DATETIME NOT NULL,
    PRIMARY KEY (id),
    CONSTRAINT fk_me_member FOREIGN KEY (member_id) REFERENCES members(id) ON DELETE CASCADE
) ENGINE=InnoDB;

CREATE TABLE sale_lines (
    id                  BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    sale_id             BIGINT UNSIGNED NOT NULL,
    line_type           VARCHAR(20) NOT NULL,
    service_id          INT UNSIGNED NULL,
    rental_asset_id     INT UNSIGNED NULL,
    member_equipment_id INT UNSIGNED NULL,
    name                VARCHAR(200) NOT NULL,
    quantity            INT NOT NULL,
    unit_price          DECIMAL(12,2) NOT NULL,
    subtotal            DECIMAL(12,2) NOT NULL,
    PRIMARY KEY (id),
    CONSTRAINT fk_sl_sale FOREIGN KEY (sale_id) REFERENCES sales(id) ON DELETE CASCADE,
    CONSTRAINT fk_sl_service FOREIGN KEY (service_id) REFERENCES services(id),
    CONSTRAINT fk_sl_asset FOREIGN KEY (rental_asset_id) REFERENCES rental_assets(id),
    CONSTRAINT fk_sl_equipment FOREIGN KEY (member_equipment_id) REFERENCES member_equipment(id),
    CONSTRAINT chk_sl CHECK (line_type IN ('service', 'rental', 'member_owned') AND quantity > 0 AND unit_price >= 0)
) ENGINE=InnoDB;

CREATE TABLE rentals (
    id           BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    asset_id     INT UNSIGNED NOT NULL,
    sale_id      BIGINT UNSIGNED NOT NULL,
    member_id    INT UNSIGNED NOT NULL,
    started_at   DATETIME NOT NULL,
    due_at       DATETIME NOT NULL,
    returned_at  DATETIME NULL,
    returned_by  INT UNSIGNED NULL,
    return_notes VARCHAR(255) NULL,
    status       VARCHAR(10) NOT NULL DEFAULT 'out',
    PRIMARY KEY (id),
    KEY idx_rentals_asset (asset_id, status),
    CONSTRAINT fk_r_asset FOREIGN KEY (asset_id) REFERENCES rental_assets(id),
    CONSTRAINT fk_r_sale FOREIGN KEY (sale_id) REFERENCES sales(id),
    CONSTRAINT fk_r_member FOREIGN KEY (member_id) REFERENCES members(id),
    CONSTRAINT fk_r_user FOREIGN KEY (returned_by) REFERENCES users(id),
    CONSTRAINT chk_r_status CHECK (status IN ('out', 'returned', 'cancelled'))
) ENGINE=InnoDB;
