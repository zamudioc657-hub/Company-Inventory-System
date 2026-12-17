-- demo_data.sql
-- Fills inventory_db with realistic DUMMY data for development and demos.
-- NOT a migration: it is not tracked in schema_migrations and must never be
-- run against a production database.
--
-- Requires migrations 001 through 020 to be applied first.
--
-- Run with (prompts for the password):
--   mysql -u <admin_user> -p < database/seed/demo_data.sql
--
-- Re-runnable: rows with natural keys (users, categories, suppliers, products,
-- firearms, notifications) are skipped if they exist, and every keyless block
-- (movements, orders, counts, customers, events, audit) is skipped if its
-- demo rows are already there.
--
-- All demo rows are identifiable for cleanup:
--   users        username   LIKE 'demo.%'
--   products     sku        LIKE 'DEMO-%'
--   firearms     asset_id   LIKE 'FA-DEMO-%'
--   receipts     number     LIKE 'RCP-DEMO-%'
--   purchase orders notes   LIKE 'DEMO-PO-%'
--
-- Demo users cannot sign in: their password_hash is not a valid hash, and
-- PasswordHasher::verifyPassword rejects it. Sign in with your real admin.

USE inventory_db;

SET NAMES utf8mb4 COLLATE utf8mb4_unicode_ci;
SET autocommit = 0;

-- ---------------------------------------------------------------------------
-- Users and roles
-- ---------------------------------------------------------------------------
INSERT IGNORE INTO users (username, password_hash, full_name, is_active) VALUES
    ('demo.admin1', 'DISABLED-DEMO-ACCOUNT', 'Dana Whitfield',    TRUE),
    ('demo.admin2', 'DISABLED-DEMO-ACCOUNT', 'Marcus Oyelaran',   TRUE),
    ('demo.staff1', 'DISABLED-DEMO-ACCOUNT', 'Priya Raman',       TRUE),
    ('demo.staff2', 'DISABLED-DEMO-ACCOUNT', 'Tomas Herrera',     TRUE),
    ('demo.staff3', 'DISABLED-DEMO-ACCOUNT', 'Hannah Lindqvist',  TRUE),
    ('demo.staff4', 'DISABLED-DEMO-ACCOUNT', 'Jamal Okafor',      FALSE);

INSERT IGNORE INTO user_roles (user_id, role_id)
SELECT u.user_id, r.role_id
FROM users u
JOIN roles r ON r.role_name = CASE
        WHEN u.username LIKE 'demo.admin%' THEN 'admin'
        ELSE 'staff' END
WHERE u.username LIKE 'demo.%';

SET @admin1 := (SELECT user_id FROM users WHERE username = 'demo.admin1');
SET @admin2 := (SELECT user_id FROM users WHERE username = 'demo.admin2');
SET @staff1 := (SELECT user_id FROM users WHERE username = 'demo.staff1');
SET @staff2 := (SELECT user_id FROM users WHERE username = 'demo.staff2');
SET @staff3 := (SELECT user_id FROM users WHERE username = 'demo.staff3');

-- ---------------------------------------------------------------------------
-- Categories and suppliers
-- ---------------------------------------------------------------------------
INSERT IGNORE INTO categories (category_name, description, is_active) VALUES
    ('Ammunition',            'Handgun, rifle, shotgun and rimfire ammunition', TRUE),
    ('Cleaning Supplies',     'Solvents, oils, patches, rods and kits',         TRUE),
    ('Safety & Protection',   'Hearing, eye protection and first aid',          TRUE),
    ('Targets & Range',       'Paper and steel targets, stands and pasters',    TRUE),
    ('Storage & Cases',       'Hard cases, locks and storage accessories',      TRUE),
    ('Accessories',           'Slings and general firearm accessories',         TRUE),
    ('Apparel',               'Branded range apparel',                          TRUE),
    ('Training Materials',    'Handbooks and course materials',                 TRUE);

INSERT IGNORE INTO suppliers
    (supplier_name, contact_name, email, phone, address, is_active) VALUES
    ('Ridgeline Ballistics Supply', 'Carla Mendes',  'orders@ridgeline.example.com',  '555-0101', '1200 Industrial Way, Boise, ID',      TRUE),
    ('Northfield Armory Care',      'Owen Park',     'sales@northfield.example.com',  '555-0102', '45 Mill Road, Northfield, MN',        TRUE),
    ('SafeSight Protective Gear',   'Ines Duarte',   'b2b@safesight.example.com',     '555-0103', '800 Harbor Blvd, Tampa, FL',          TRUE),
    ('Bullseye Range Supply',       'Gus Hoffman',   'info@bullseye.example.com',     '555-0104', '9 Cattle Drive, Amarillo, TX',        TRUE),
    ('Keystone Storage Solutions',  'Nadia Ferreira','accounts@keystone.example.com', '555-0105', '310 Foundry St, Allentown, PA',       TRUE),
    ('Summit Apparel & Print',      'Leo Tran',      'hello@summitprint.example.com', '555-0106', '77 Alpine Ave, Boulder, CO',          TRUE);

-- ---------------------------------------------------------------------------
-- Products (quantity is the final on-hand count; movements below reconcile)
-- ---------------------------------------------------------------------------
DROP TEMPORARY TABLE IF EXISTS tmp_prod;
CREATE TEMPORARY TABLE tmp_prod (
    sku VARCHAR(50), pname VARCHAR(150), descr TEXT, cat VARCHAR(100),
    sup VARCHAR(150), price DECIMAL(12,2), qty INT, reorder INT,
    unit VARCHAR(20), active TINYINT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_prod VALUES
 ('DEMO-AMM-9MM-115','9mm Luger FMJ 115gr (50 rd box)','Range-grade full metal jacket','Ammunition','Ridgeline Ballistics Supply',21.99,420,100,'box',1),
 ('DEMO-AMM-9MM-124','9mm Luger JHP 124gr (50 rd box)','Defensive jacketed hollow point','Ammunition','Ridgeline Ballistics Supply',29.99,85,100,'box',1),
 ('DEMO-AMM-45-230','.45 ACP FMJ 230gr (50 rd box)','Range-grade full metal jacket','Ammunition','Ridgeline Ballistics Supply',34.50,260,80,'box',1),
 ('DEMO-AMM-223-55','.223 Rem FMJ 55gr (20 rd box)','Rifle training ammunition','Ammunition','Ridgeline Ballistics Supply',14.75,600,150,'box',1),
 ('DEMO-AMM-308-168','.308 Win BTHP 168gr (20 rd box)','Match-grade boat tail hollow point','Ammunition','Ridgeline Ballistics Supply',32.00,140,60,'box',1),
 ('DEMO-AMM-12G-BIRD','12ga 2-3/4 in Birdshot #7.5 (25 rd box)','Light target load','Ammunition','Ridgeline Ballistics Supply',8.99,0,50,'box',1),
 ('DEMO-AMM-22LR-40','.22 LR 40gr (500 rd brick)','Rimfire plinking ammunition','Ammunition','Ridgeline Ballistics Supply',38.00,75,40,'brick',1),
 ('DEMO-CLN-KIT-UNI','Universal Cleaning Kit','Multi-caliber kit with case','Cleaning Supplies','Northfield Armory Care',39.95,48,15,'kit',1),
 ('DEMO-CLN-OIL-4OZ','Gun Oil 4 oz','Lubricant and preservative','Cleaning Supplies','Northfield Armory Care',8.49,120,40,'bottle',1),
 ('DEMO-CLN-SOLV-8','Bore Solvent 8 oz','Copper and carbon solvent','Cleaning Supplies','Northfield Armory Care',11.25,12,25,'bottle',1),
 ('DEMO-CLN-PATCH','Cotton Cleaning Patches (500 pk)','Pre-cut patches','Cleaning Supplies','Northfield Armory Care',9.99,94,30,'pack',1),
 ('DEMO-CLN-ROD','Carbon Fiber Cleaning Rod 36 in','Coated one-piece rod','Cleaning Supplies','Northfield Armory Care',24.50,33,10,'pcs',1),
 ('DEMO-SAF-EAR-MUFF','Electronic Ear Muffs NRR 25','Amplifying electronic hearing protection','Safety & Protection','SafeSight Protective Gear',79.00,40,12,'pcs',1),
 ('DEMO-SAF-EAR-PLUG','Foam Ear Plugs (100 pair)','Disposable NRR 32 plugs','Safety & Protection','SafeSight Protective Gear',19.99,55,20,'box',1),
 ('DEMO-SAF-EYE','Ballistic Shooting Glasses','ANSI Z87.1 rated','Safety & Protection','SafeSight Protective Gear',22.00,8,15,'pcs',1),
 ('DEMO-SAF-FAK','Range First Aid Kit','Trauma-focused kit','Safety & Protection','SafeSight Protective Gear',45.00,14,5,'kit',1),
 ('DEMO-SAF-FLAG','Chamber Safety Flag (10 pk)','High-visibility empty chamber indicators','Safety & Protection','SafeSight Protective Gear',6.50,70,25,'pack',1),
 ('DEMO-TGT-PAPER','Paper Targets 8 in Bullseye (100 pk)','White/black bullseye','Targets & Range','Bullseye Range Supply',15.00,260,50,'pack',1),
 ('DEMO-TGT-STEEL','AR500 Steel Gong 8 in','Hardened steel with hanger','Targets & Range','Bullseye Range Supply',89.00,6,4,'pcs',1),
 ('DEMO-TGT-STAND','Target Stands (pair)','Folding steel stands','Targets & Range','Bullseye Range Supply',28.00,22,8,'pair',1),
 ('DEMO-TGT-PASTER','Target Pasters (500 pk)','Self-adhesive repair pasters','Targets & Range','Bullseye Range Supply',5.25,100,30,'pack',1),
 ('DEMO-STR-CASE-PIS','Hard Pistol Case','Foam-lined lockable case','Storage & Cases','Keystone Storage Solutions',54.00,26,8,'pcs',1),
 ('DEMO-STR-CASE-RIF','Hard Rifle Case 46 in','Wheeled, foam-lined case','Storage & Cases','Keystone Storage Solutions',129.00,11,4,'pcs',1),
 ('DEMO-STR-LOCK','Cable Gun Lock','Keyed cable lock','Storage & Cases','Keystone Storage Solutions',7.99,50,50,'pcs',1),
 ('DEMO-ACC-SLING','Two-Point Rifle Sling','Padded adjustable sling','Accessories','Keystone Storage Solutions',29.99,31,10,'pcs',1),
 ('DEMO-APP-CAP','Range Cap (Logo)','Embroidered cap','Apparel','Summit Apparel & Print',18.00,45,20,'pcs',1),
 ('DEMO-APP-TSHIRT','Range T-Shirt (Logo) M','Cotton crew neck','Apparel','Summit Apparel & Print',21.00,45,15,'pcs',1),
 ('DEMO-TRN-MANUAL','Firearm Safety Handbook','Course companion handbook','Training Materials','Summit Apparel & Print',12.50,80,20,'pcs',1),
 ('DEMO-ACC-HOLSTER-X','Discontinued Holster Model X','Superseded model, clearance','Accessories','Keystone Storage Solutions',35.00,3,0,'pcs',0);

INSERT IGNORE INTO products
    (sku, product_name, description, category_id, supplier_id, unit_price,
     quantity, reorder_level, unit, is_active)
SELECT t.sku, t.pname, t.descr, c.category_id, s.supplier_id, t.price,
       t.qty, t.reorder, t.unit, t.active
FROM tmp_prod t
JOIN categories c ON c.category_name = t.cat
JOIN suppliers  s ON s.supplier_name = t.sup;

-- Ammunition details
DROP TEMPORARY TABLE IF EXISTS tmp_amm;
CREATE TEMPORARY TABLE tmp_amm (
    sku VARCHAR(50), mfr VARCHAR(150), cal VARCHAR(50), ptype VARCHAR(100),
    pkg VARCHAR(30), upp INT, sref VARCHAR(100), doc VARCHAR(255),
    loc VARCHAR(100), reg VARCHAR(100)
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_amm VALUES
 ('DEMO-AMM-9MM-115','Ridgeline Ballistics','9mm Luger','FMJ','box',50,'RB-9115','DOC-2026-0101','Vault A / Shelf 1','Class C'),
 ('DEMO-AMM-9MM-124','Ridgeline Ballistics','9mm Luger','JHP','box',50,'RB-9124','DOC-2026-0102','Vault A / Shelf 1','Class C'),
 ('DEMO-AMM-45-230','Ridgeline Ballistics','.45 ACP','FMJ','box',50,'RB-45230','DOC-2026-0103','Vault A / Shelf 2','Class C'),
 ('DEMO-AMM-223-55','Ridgeline Ballistics','.223 Remington','FMJ','box',20,'RB-22355','DOC-2026-0104','Vault A / Shelf 3','Class C'),
 ('DEMO-AMM-308-168','Ridgeline Ballistics','.308 Winchester','BTHP','box',20,'RB-308168','DOC-2026-0105','Vault A / Shelf 3','Class C'),
 ('DEMO-AMM-12G-BIRD','Ridgeline Ballistics','12 gauge','Birdshot','box',25,'RB-12G75','DOC-2026-0106','Vault B / Shelf 1','Class C'),
 ('DEMO-AMM-22LR-40','Ridgeline Ballistics','.22 LR','LRN','brick',500,'RB-22LR40','DOC-2026-0107','Vault B / Shelf 2','Class C');

INSERT IGNORE INTO ammunition_details
    (product_id, manufacturer, caliber, product_type, packaging_unit,
     units_per_package, supplier_reference, documentation_reference,
     storage_location, regulatory_classification)
SELECT p.product_id, a.mfr, a.cal, a.ptype, a.pkg, a.upp, a.sref, a.doc,
       a.loc, a.reg
FROM tmp_amm a JOIN products p ON p.sku = a.sku;

-- ---------------------------------------------------------------------------
-- Stock movements. Signed quantities: IN positive, OUT negative, ADJUSTMENT
-- either. An opening-balance IN is derived per product so that the movement
-- history sums exactly to products.quantity.
-- ---------------------------------------------------------------------------
SET @mv_seeded := (SELECT COUNT(*) FROM stock_movements
                   WHERE reference_no LIKE 'DEMO-%');

DROP TEMPORARY TABLE IF EXISTS tmp_mv;
CREATE TEMPORARY TABLE tmp_mv (
    sku VARCHAR(50), mtype VARCHAR(12), qty INT, d INT,
    ref VARCHAR(100), note VARCHAR(500)
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_mv VALUES
 ('DEMO-AMM-9MM-115','OUT',-150,80,'DEMO-SO-1001','Range sales'),
 ('DEMO-AMM-9MM-115','IN', 300,60,'DEMO-GRN-2001','Supplier delivery'),
 ('DEMO-AMM-9MM-115','OUT',-230,30,'DEMO-SO-1042','Range sales'),
 ('DEMO-AMM-9MM-124','OUT',-120,45,'DEMO-SO-1020','Counter sales'),
 ('DEMO-AMM-9MM-124','OUT',-60,12,'DEMO-SO-1061','Counter sales'),
 ('DEMO-AMM-45-230','OUT',-90,50,'DEMO-SO-1015','Range sales'),
 ('DEMO-AMM-45-230','IN', 100,35,'DEMO-GRN-2003','Supplier delivery'),
 ('DEMO-AMM-45-230','OUT',-70,20,'DEMO-SO-1050','Range sales'),
 ('DEMO-AMM-223-55','OUT',-200,70,'DEMO-SO-1003','Course use'),
 ('DEMO-AMM-223-55','OUT',-150,40,'DEMO-SO-1030','Range sales'),
 ('DEMO-AMM-223-55','IN', 400,38,'DEMO-GRN-2004','Supplier delivery'),
 ('DEMO-AMM-223-55','OUT',-120,9,'DEMO-SO-1066','Range sales'),
 ('DEMO-AMM-308-168','OUT',-40,33,'DEMO-SO-1035','Counter sales'),
 ('DEMO-AMM-308-168','OUT',-20,5,'DEMO-SO-1070','Counter sales'),
 ('DEMO-AMM-12G-BIRD','OUT',-40,25,'DEMO-SO-1046','Counter sales'),
 ('DEMO-AMM-12G-BIRD','OUT',-10,3,'DEMO-SO-1072','Counter sales'),
 ('DEMO-AMM-22LR-40','OUT',-25,28,'DEMO-SO-1040','Counter sales'),
 ('DEMO-AMM-22LR-40','OUT',-20,7,'DEMO-SO-1068','Counter sales'),
 ('DEMO-CLN-KIT-UNI','OUT',-12,44,'DEMO-SO-1018','Counter sales'),
 ('DEMO-CLN-KIT-UNI','OUT',-6,11,'DEMO-SO-1059','Counter sales'),
 ('DEMO-CLN-OIL-4OZ','OUT',-80,52,'DEMO-SO-1012','Counter sales'),
 ('DEMO-CLN-OIL-4OZ','IN', 100,51,'DEMO-GRN-2002','Supplier delivery'),
 ('DEMO-CLN-OIL-4OZ','OUT',-30,10,'DEMO-SO-1063','Counter sales'),
 ('DEMO-CLN-SOLV-8','OUT',-35,41,'DEMO-SO-1026','Counter sales'),
 ('DEMO-CLN-SOLV-8','OUT',-10,6,'DEMO-SO-1069','Counter sales'),
 ('DEMO-CLN-PATCH','ADJUSTMENT',4,14,'DEMO-ADJ-3001','Cycle count correction'),
 ('DEMO-SAF-EYE','OUT',-30,36,'DEMO-SO-1028','Counter and rental use'),
 ('DEMO-SAF-EYE','ADJUSTMENT',-1,15,'DEMO-ADJ-3002','Cracked lens write-off'),
 ('DEMO-SAF-EYE','IN', 40,18,'DEMO-PO-3','Purchase order received'),
 ('DEMO-SAF-EYE','OUT',-25,4,'DEMO-SO-1071','Counter and rental use'),
 ('DEMO-SAF-EAR-MUFF','OUT',-8,30,'DEMO-SO-1034','Counter sales'),
 ('DEMO-SAF-EAR-MUFF','IN', 10,18,'DEMO-PO-3','Purchase order received'),
 ('DEMO-SAF-FAK','ADJUSTMENT',-1,21,'DEMO-ADJ-3003','Expired contents removed'),
 ('DEMO-TGT-PAPER','OUT',-120,46,'DEMO-SO-1021','Range use'),
 ('DEMO-TGT-PAPER','IN', 200,44,'DEMO-GRN-2005','Supplier delivery'),
 ('DEMO-TGT-STEEL','OUT',-3,19,'DEMO-SO-1052','Counter sales'),
 ('DEMO-STR-LOCK','OUT',-60,37,'DEMO-SO-1031','Counter sales'),
 ('DEMO-STR-LOCK','OUT',-40,8,'DEMO-SO-1067','Counter sales'),
 ('DEMO-APP-CAP','OUT',-15,22,'DEMO-SO-1048','Counter sales'),
 ('DEMO-ACC-HOLSTER-X','OUT',-5,90,'DEMO-SO-1002','Clearance sales');

-- Opening balances, back-dated 120 days.
INSERT INTO stock_movements
    (product_id, movement_type, quantity_change, reference_no, notes, created_at)
SELECT p.product_id, 'IN', p.quantity - COALESCE(m.total, 0),
       'DEMO-OPENING', 'Opening balance', NOW() - INTERVAL 120 DAY
FROM products p
LEFT JOIN (
    SELECT sku, SUM(qty) AS total FROM tmp_mv GROUP BY sku
) m ON m.sku = p.sku
WHERE p.sku LIKE 'DEMO-%'
  AND p.quantity - COALESCE(m.total, 0) > 0
  AND @mv_seeded = 0;

INSERT INTO stock_movements
    (product_id, movement_type, quantity_change, reference_no, notes, created_at)
SELECT p.product_id, t.mtype, t.qty, t.ref, t.note, NOW() - INTERVAL t.d DAY
FROM tmp_mv t JOIN products p ON p.sku = t.sku
WHERE @mv_seeded = 0;

-- ---------------------------------------------------------------------------
-- Stock batches (ammunition lots; remaining equals current on-hand)
-- ---------------------------------------------------------------------------
DROP TEMPORARY TABLE IF EXISTS tmp_batch;
CREATE TEMPORARY TABLE tmp_batch (
    sku VARCHAR(50), lot VARCHAR(100), mfg_m INT, exp_m INT, extra INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_batch VALUES
 ('DEMO-AMM-9MM-115','LOT-2026-9115',6,60,200),
 ('DEMO-AMM-9MM-124','LOT-2026-9124',5,48,100),
 ('DEMO-AMM-45-230','LOT-2026-4523',7,60,120),
 ('DEMO-AMM-223-55','LOT-2026-2235',4,72,250),
 ('DEMO-AMM-308-168','LOT-2025-3081',9,66,40),
 ('DEMO-AMM-22LR-40','LOT-2026-22LR',3,36,25);

INSERT INTO stock_batches
    (product_id, batch_number, manufacturing_date, expiration_date,
     received_quantity, remaining_quantity, supplier_reference, received_at)
SELECT p.product_id, b.lot,
       CURDATE() - INTERVAL b.mfg_m MONTH,
       CURDATE() + INTERVAL b.exp_m MONTH,
       p.quantity + b.extra, p.quantity, 'DEMO-GRN', NOW() - INTERVAL 40 DAY
FROM tmp_batch b JOIN products p ON p.sku = b.sku
WHERE NOT EXISTS (SELECT 1 FROM stock_batches sb
                  WHERE sb.product_id = p.product_id
                    AND sb.batch_number = b.lot);

-- ---------------------------------------------------------------------------
-- Purchase orders
-- ---------------------------------------------------------------------------
SET @po_seeded := (SELECT COUNT(*) FROM purchase_orders
                   WHERE notes LIKE 'DEMO-PO-%');

DROP TEMPORARY TABLE IF EXISTS tmp_po;
CREATE TEMPORARY TABLE tmp_po (
    note VARCHAR(500), sup VARCHAR(150), status VARCHAR(12),
    creator VARCHAR(100), d INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_po VALUES
 ('DEMO-PO-1: Defensive ammo and rimfire restock','Ridgeline Ballistics Supply','pending','demo.admin1',3),
 ('DEMO-PO-2: Cleaning consumables','Northfield Armory Care','approved','demo.admin2',9),
 ('DEMO-PO-3: Eye and ear protection restock','SafeSight Protective Gear','received','demo.admin1',24),
 ('DEMO-PO-4: Steel targets (no longer needed)','Bullseye Range Supply','cancelled','demo.admin2',16),
 ('DEMO-PO-5: Pistol cases','Keystone Storage Solutions','pending','demo.admin2',1);

INSERT INTO purchase_orders (supplier_id, status, created_by, notes, created_at)
SELECT s.supplier_id, t.status, u.user_id, t.note, NOW() - INTERVAL t.d DAY
FROM tmp_po t
JOIN suppliers s ON s.supplier_name = t.sup
JOIN users u ON u.username = t.creator
WHERE @po_seeded = 0;

DROP TEMPORARY TABLE IF EXISTS tmp_poi;
CREATE TEMPORARY TABLE tmp_poi (
    note VARCHAR(500), sku VARCHAR(50), qty INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_poi VALUES
 ('DEMO-PO-1: Defensive ammo and rimfire restock','DEMO-AMM-9MM-124',200),
 ('DEMO-PO-1: Defensive ammo and rimfire restock','DEMO-AMM-22LR-40',100),
 ('DEMO-PO-2: Cleaning consumables','DEMO-CLN-SOLV-8',60),
 ('DEMO-PO-2: Cleaning consumables','DEMO-CLN-PATCH',40),
 ('DEMO-PO-3: Eye and ear protection restock','DEMO-SAF-EYE',40),
 ('DEMO-PO-3: Eye and ear protection restock','DEMO-SAF-EAR-MUFF',10),
 ('DEMO-PO-4: Steel targets (no longer needed)','DEMO-TGT-STEEL',20),
 ('DEMO-PO-5: Pistol cases','DEMO-STR-CASE-PIS',15);

INSERT INTO purchase_order_items (purchase_order_id, product_id, requested_quantity)
SELECT po.purchase_order_id, p.product_id, i.qty
FROM tmp_poi i
JOIN purchase_orders po ON po.notes = i.note
JOIN products p ON p.sku = i.sku
WHERE @po_seeded = 0;

DROP TEMPORARY TABLE IF EXISTS tmp_poh;
CREATE TEMPORARY TABLE tmp_poh (
    note VARCHAR(500), status VARCHAR(12), who VARCHAR(100), d INT,
    hnote VARCHAR(500)
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_poh VALUES
 ('DEMO-PO-1: Defensive ammo and rimfire restock','pending','demo.admin1',3,'Order created'),
 ('DEMO-PO-2: Cleaning consumables','pending','demo.admin2',9,'Order created'),
 ('DEMO-PO-2: Cleaning consumables','approved','demo.admin1',8,'Approved for ordering'),
 ('DEMO-PO-3: Eye and ear protection restock','pending','demo.admin1',24,'Order created'),
 ('DEMO-PO-3: Eye and ear protection restock','approved','demo.admin2',23,'Approved'),
 ('DEMO-PO-3: Eye and ear protection restock','received','demo.admin1',18,'Goods received in full'),
 ('DEMO-PO-4: Steel targets (no longer needed)','pending','demo.admin2',16,'Order created'),
 ('DEMO-PO-4: Steel targets (no longer needed)','cancelled','demo.admin2',15,'Cancelled, stock sufficient'),
 ('DEMO-PO-5: Pistol cases','pending','demo.admin2',1,'Order created');

INSERT INTO purchase_order_status_history
    (purchase_order_id, status, changed_by, changed_at, note)
SELECT po.purchase_order_id, h.status, u.user_id, NOW() - INTERVAL h.d DAY, h.hnote
FROM tmp_poh h
JOIN purchase_orders po ON po.notes = h.note
JOIN users u ON u.username = h.who
WHERE @po_seeded = 0;

-- ---------------------------------------------------------------------------
-- Stock count assignments
-- ---------------------------------------------------------------------------
SET @asg_seeded := (SELECT COUNT(*) FROM record_assignments
                    WHERE stock_count_ref LIKE 'DEMO-SC-%'
                       OR notes LIKE 'DEMO:%');

DROP TEMPORARY TABLE IF EXISTS tmp_asg;
CREATE TEMPORARY TABLE tmp_asg (
    ref VARCHAR(32), sku VARCHAR(50), assignee VARCHAR(100), atype VARCHAR(20),
    astatus VARCHAR(20), variance INT, approval VARCHAR(20), due INT,
    d INT, notes VARCHAR(500), cnotes VARCHAR(500)
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_asg VALUES
 ('DEMO-SC-001','DEMO-AMM-9MM-115','demo.staff1','STOCK_COUNT','COMPLETED',0,'NOT_REQUIRED',-12,14,'DEMO: Monthly ammunition count','Count matches system'),
 ('DEMO-SC-002','DEMO-CLN-SOLV-8','demo.staff2','STOCK_COUNT','COMPLETED',-3,'PENDING',-6,10,'DEMO: Cleaning aisle count','Three bottles missing'),
 ('DEMO-SC-003','DEMO-SAF-EYE','demo.staff3','STOCK_COUNT','IN_PROGRESS',NULL,'NOT_REQUIRED',2,2,'DEMO: Safety gear count',NULL),
 ('DEMO-SC-004','DEMO-AMM-223-55','demo.staff1','STOCK_COUNT','PENDING',NULL,'NOT_REQUIRED',5,1,'DEMO: Rifle ammunition count',NULL),
 ('DEMO-SC-005','DEMO-TGT-STEEL','demo.staff2','STOCK_COUNT','PENDING',NULL,'NOT_REQUIRED',-4,12,'DEMO: Overdue steel target count',NULL),
 ('DEMO-SC-006','DEMO-STR-LOCK','demo.staff3','STOCK_COUNT','CANCELLED',NULL,'NOT_REQUIRED',-9,20,'DEMO: Cancelled, merged into larger count','Duplicate task'),
 (NULL,'DEMO-APP-CAP','demo.staff1','REVIEW','PENDING',NULL,'NOT_REQUIRED',7,3,'DEMO: Review pricing for apparel',NULL);

INSERT INTO record_assignments
    (stock_count_ref, product_id, assigned_to, assigned_by, assignment_type,
     assignment_status, expected_quantity, actual_quantity, variance,
     approval_status, assigned_at, due_date, started_at, completed_at,
     notes, completion_notes)
SELECT a.ref, p.product_id, au.user_id, @admin1, a.atype, a.astatus,
       IF(a.atype = 'STOCK_COUNT', p.quantity, NULL),
       IF(a.astatus = 'COMPLETED', p.quantity + a.variance, NULL),
       IF(a.astatus = 'COMPLETED', a.variance, NULL),
       a.approval,
       NOW() - INTERVAL a.d DAY,
       CURDATE() + INTERVAL a.due DAY,
       IF(a.astatus IN ('IN_PROGRESS', 'COMPLETED'),
          NOW() - INTERVAL (a.d - 1) DAY, NULL),
       IF(a.astatus = 'COMPLETED', NOW() - INTERVAL (a.d - 2) DAY, NULL),
       a.notes, a.cnotes
FROM tmp_asg a
JOIN products p ON p.sku = a.sku
JOIN users au ON au.username = a.assignee
WHERE @asg_seeded = 0;

-- ---------------------------------------------------------------------------
-- Customers, transactions and payments
-- ---------------------------------------------------------------------------
DROP TEMPORARY TABLE IF EXISTS tmp_cust;
CREATE TEMPORARY TABLE tmp_cust (
    fn VARCHAR(100), ln VARCHAR(100), email VARCHAR(254), phone VARCHAR(50),
    vstatus VARCHAR(20), vmethod VARCHAR(20), vref VARCHAR(100),
    mtype VARCHAR(100), mstatus VARCHAR(20), m_start INT, m_end INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_cust VALUES
 ('Robert','Calloway','rob.calloway@example.com','555-0111','VERIFIED','GOVERNMENT_ID','DEMO-ID-0001','Annual Member','ACTIVE',-200,165),
 ('Elena','Vasquez','elena.vasquez@example.com','555-0112','VERIFIED','PASSPORT','DEMO-PP-0002','Annual Member','ACTIVE',-90,275),
 ('Wei','Zhang','wei.zhang@example.com','555-0113','VERIFIED','GOVERNMENT_ID','DEMO-ID-0003','Monthly Member','ACTIVE',-20,10),
 ('Samuel','Brooks','sam.brooks@example.com','555-0114','VERIFIED','GOVERNMENT_ID','DEMO-ID-0004','Annual Member','EXPIRED',-400,-35),
 ('Aisha','Khan','aisha.khan@example.com','555-0115','NOT_VERIFIED',NULL,'','','NONE',NULL,NULL),
 ('Liam','Fitzgerald','liam.fitzgerald@example.com','555-0116','VERIFIED','OTHER','DEMO-OT-0006','Annual Member','SUSPENDED',-150,215),
 ('Grace','Nakamura','grace.nakamura@example.com','555-0117','VERIFIED','GOVERNMENT_ID','DEMO-ID-0007','','NONE',NULL,NULL),
 ('Victor','Petrov','victor.petrov@example.com','555-0118','REJECTED','OTHER','DEMO-OT-0008','','NONE',NULL,NULL),
 ('Maria','Santos','maria.santos@example.com','555-0119','NOT_VERIFIED',NULL,'','','NONE',NULL,NULL),
 ('Ethan','Walker','ethan.walker@example.com','555-0120','VERIFIED','PASSPORT','DEMO-PP-0010','Corporate','ACTIVE',-60,305);

INSERT INTO customers
    (first_name, last_name, email, phone, verification_status,
     verification_method, verification_reference, verified_by, verified_at,
     membership_type, membership_status, membership_starts_at,
     membership_ends_at, created_by, updated_by)
SELECT c.fn, c.ln, c.email, c.phone, c.vstatus, c.vmethod, c.vref,
       IF(c.vstatus = 'NOT_VERIFIED', NULL, @admin1),
       IF(c.vstatus = 'NOT_VERIFIED', NULL, NOW() - INTERVAL 30 DAY),
       c.mtype, c.mstatus,
       IF(c.m_start IS NULL, NULL, CURDATE() + INTERVAL c.m_start DAY),
       IF(c.m_end IS NULL, NULL, CURDATE() + INTERVAL c.m_end DAY),
       @admin1, @admin1
FROM tmp_cust c
WHERE NOT EXISTS (SELECT 1 FROM customers x WHERE x.email = c.email);

SET @tx_seeded := (SELECT COUNT(*) FROM customer_transactions
                   WHERE receipt_number LIKE 'RCP-DEMO-%');

DROP TEMPORARY TABLE IF EXISTS tmp_tx;
CREATE TEMPORARY TABLE tmp_tx (
    receipt VARCHAR(30), email VARCHAR(254), ttype VARCHAR(10),
    descr VARCHAR(500), amount DECIMAL(12,2), tstatus VARCHAR(12),
    due INT, d INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_tx VALUES
 ('RCP-DEMO-0001','rob.calloway@example.com','SALE','Ammunition purchase: 4 boxes 9mm FMJ',87.96,'COMPLETED',NULL,40),
 ('RCP-DEMO-0002','elena.vasquez@example.com','SERVICE','Firearm cleaning and inspection',45.00,'COMPLETED',NULL,35),
 ('RCP-DEMO-0003','wei.zhang@example.com','RENTAL','Pistol rental with lane, 2 hours',35.00,'COMPLETED',-28,28),
 ('RCP-DEMO-0004','ethan.walker@example.com','SALE','Hearing and eye protection set',101.00,'COMPLETED',NULL,26),
 ('RCP-DEMO-0005','sam.brooks@example.com','SALE','Hard pistol case',54.00,'COMPLETED',NULL,24),
 ('RCP-DEMO-0006','liam.fitzgerald@example.com','SERVICE','Safety course enrollment',120.00,'OPEN',NULL,20),
 ('RCP-DEMO-0007','rob.calloway@example.com','RENTAL','Rifle rental, weekend',60.00,'OPEN',2,3),
 ('RCP-DEMO-0008','grace.nakamura@example.com','SALE','Cleaning kit and oil',48.44,'COMPLETED',NULL,18),
 ('RCP-DEMO-0009','elena.vasquez@example.com','RENTAL','Pistol rental',35.00,'OPEN',-3,5),
 ('RCP-DEMO-0010','aisha.khan@example.com','SALE','Paper targets, 3 packs',45.00,'CANCELLED',NULL,15),
 ('RCP-DEMO-0011','wei.zhang@example.com','SALE','.22 LR ammunition brick',38.00,'COMPLETED',NULL,12),
 ('RCP-DEMO-0012','ethan.walker@example.com','SERVICE','Private range session',150.00,'OPEN',NULL,2),
 ('RCP-DEMO-0013','maria.santos@example.com','SALE','Range cap and t-shirt',39.00,'COMPLETED',NULL,9),
 ('RCP-DEMO-0014','sam.brooks@example.com','SERVICE','Sight alignment service',55.00,'COMPLETED',NULL,6);

INSERT INTO customer_transactions
    (customer_id, transaction_type, description, amount, transaction_status,
     rental_due_date, receipt_number, created_by, updated_by, created_at)
SELECT c.customer_id, t.ttype, t.descr, t.amount, t.tstatus,
       IF(t.due IS NULL, NULL, CURDATE() + INTERVAL t.due DAY),
       t.receipt, @staff1, @staff1, NOW() - INTERVAL t.d DAY
FROM tmp_tx t
JOIN customers c ON c.email = t.email
WHERE @tx_seeded = 0;

DROP TEMPORARY TABLE IF EXISTS tmp_pay;
CREATE TEMPORARY TABLE tmp_pay (
    receipt VARCHAR(30), ptype VARCHAR(10), amount DECIMAL(12,2),
    method VARCHAR(20), pstatus VARCHAR(12), pref VARCHAR(100), d INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_pay VALUES
 ('RCP-DEMO-0001','PAYMENT',87.96,'CARD','COMPLETED','DEMO-PAY-001',40),
 ('RCP-DEMO-0002','PAYMENT',45.00,'CASH','COMPLETED','DEMO-PAY-002',35),
 ('RCP-DEMO-0003','PAYMENT',35.00,'CARD','COMPLETED','DEMO-PAY-003',28),
 ('RCP-DEMO-0004','PAYMENT',101.00,'CARD','COMPLETED','DEMO-PAY-004',26),
 ('RCP-DEMO-0005','PAYMENT',54.00,'CASH','COMPLETED','DEMO-PAY-005',24),
 ('RCP-DEMO-0005','REFUND',20.00,'CASH','COMPLETED','DEMO-PAY-005R',22),
 ('RCP-DEMO-0006','PAYMENT',60.00,'CARD','COMPLETED','DEMO-PAY-006',20),
 ('RCP-DEMO-0007','PAYMENT',30.00,'CASH','COMPLETED','DEMO-PAY-007',3),
 ('RCP-DEMO-0008','PAYMENT',48.44,'BANK_TRANSFER','COMPLETED','DEMO-PAY-008',18),
 ('RCP-DEMO-0011','PAYMENT',38.00,'CASH','COMPLETED','DEMO-PAY-011',12),
 ('RCP-DEMO-0012','PAYMENT',150.00,'CARD','PENDING','DEMO-PAY-012',2),
 ('RCP-DEMO-0013','PAYMENT',39.00,'CARD','COMPLETED','DEMO-PAY-013',9),
 ('RCP-DEMO-0014','PAYMENT',55.00,'CARD','FAILED','DEMO-PAY-014A',6),
 ('RCP-DEMO-0014','PAYMENT',55.00,'CASH','COMPLETED','DEMO-PAY-014B',6);

INSERT INTO customer_payments
    (transaction_id, payment_type, amount, payment_method, payment_status,
     payment_reference, recorded_by, updated_by, created_at)
SELECT tx.transaction_id, p.ptype, p.amount, p.method, p.pstatus, p.pref,
       @staff1, @staff1, NOW() - INTERVAL p.d DAY
FROM tmp_pay p
JOIN customer_transactions tx ON tx.receipt_number = p.receipt
WHERE @tx_seeded = 0;

-- ---------------------------------------------------------------------------
-- Firearm registry, events and issuance
-- ---------------------------------------------------------------------------
DROP TEMPORARY TABLE IF EXISTS tmp_fa;
CREATE TEMPORARY TABLE tmp_fa (
    asset VARCHAR(50), mfr VARCHAR(150), model VARCHAR(150), serial VARCHAR(100),
    cal VARCHAR(50), acq_d INT, src VARCHAR(200), own VARCHAR(200),
    reg VARCHAR(255), astatus VARCHAR(20), cstatus VARCHAR(20),
    custodian VARCHAR(150), loc VARCHAR(150), li_d INT, nd_d INT,
    lres VARCHAR(20), mstat VARCHAR(20), cleared TINYINT, reinsp TINYINT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_fa VALUES
 ('FA-DEMO-001','Glock','G19 Gen5','DEMO-SN-A10001','9mm Luger',600,'Ridgeline Ballistics Supply','Company-owned','REG-DEMO-0001','ACTIVE','IN_STORAGE','','Armory Safe 1',45,320,'PASS','NONE',1,0),
 ('FA-DEMO-002','Smith & Wesson','M&P9 Shield','DEMO-SN-A10002','9mm Luger',540,'Ridgeline Ballistics Supply','Company-owned','REG-DEMO-0002','ACTIVE','ISSUED','Priya Raman','Armory Safe 1',30,335,'PASS','NONE',1,0),
 ('FA-DEMO-003','Ruger','10/22 Takedown','DEMO-SN-A10003','.22 LR',480,'Trade-in','Company-owned','REG-DEMO-0003','ACTIVE','ISSUED','Hannah Lindqvist','Armory Safe 2',60,305,'PASS','NONE',1,0),
 ('FA-DEMO-004','Remington','870 Express','DEMO-SN-A10004','12 gauge',720,'Ridgeline Ballistics Supply','Company-owned','REG-DEMO-0004','ACTIVE','IN_REPAIR','Gunsmith (external)','Workshop',20,NULL,'NEEDS_MAINTENANCE','IN_PROGRESS',0,1),
 ('FA-DEMO-005','Sig Sauer','P320 Compact','DEMO-SN-A10005','.45 ACP',400,'Ridgeline Ballistics Supply','Company-owned','REG-DEMO-0005','OUT_OF_SERVICE','IN_STORAGE','','Quarantine Locker',15,NULL,'FAIL','NONE',0,1),
 ('FA-DEMO-006','Springfield Armory','Hellcat','DEMO-SN-A10006','9mm Luger',365,'Customer consignment','Consigned','REG-DEMO-0006','ACTIVE','IN_STORAGE','','Armory Safe 2',200,-12,'PASS','NONE',1,0),
 ('FA-DEMO-007','Colt','Python','DEMO-SN-A10007','.357 Magnum',900,'Estate purchase','Company-owned','REG-DEMO-0007','DISPOSED','DISPOSED','','',150,NULL,'PASS','NONE',1,0),
 ('FA-DEMO-008','Savage','Axis II','DEMO-SN-A10008','.308 Winchester',300,'Ridgeline Ballistics Supply','Company-owned','REG-DEMO-0008','ACTIVE','IN_STORAGE','','Armory Safe 3',10,355,'PASS','NONE',1,0);

INSERT IGNORE INTO firearms
    (asset_id, manufacturer, firearm_model, serial_number, caliber,
     acquisition_date, acquisition_source, ownership_info,
     registration_reference, asset_status, custody_status, current_custodian,
     storage_location, last_inspection_date, next_inspection_due,
     last_inspection_result, last_inspected_by, maintenance_status,
     cleared_for_service, reinspection_required, created_by, updated_by)
SELECT f.asset, f.mfr, f.model, f.serial, f.cal,
       CURDATE() - INTERVAL f.acq_d DAY, f.src, f.own, f.reg, f.astatus,
       f.cstatus, f.custodian, f.loc,
       CURDATE() - INTERVAL f.li_d DAY,
       IF(f.nd_d IS NULL, NULL, CURDATE() + INTERVAL f.nd_d DAY),
       f.lres, @admin2, f.mstat, f.cleared, f.reinsp, @admin1, @admin1
FROM tmp_fa f;

SET @fe_seeded := (SELECT COUNT(*) FROM firearm_events e
                   JOIN firearms f ON f.firearm_id = e.firearm_id
                   WHERE f.asset_id LIKE 'FA-DEMO-%');

DROP TEMPORARY TABLE IF EXISTS tmp_fe;
CREATE TEMPORARY TABLE tmp_fe (
    asset VARCHAR(50), etype VARCHAR(20), prev TEXT, newv TEXT,
    ref VARCHAR(100), details TEXT, who VARCHAR(100), d INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_fe VALUES
 ('FA-DEMO-001','REGISTERED','','FA-DEMO-001','REG-DEMO-0001','Added to registry','demo.admin1',600),
 ('FA-DEMO-001','INSPECTION','','PASS','INS-DEMO-001','Annual inspection passed','demo.admin2',45),
 ('FA-DEMO-002','REGISTERED','','FA-DEMO-002','REG-DEMO-0002','Added to registry','demo.admin1',540),
 ('FA-DEMO-002','INSPECTION','','PASS','INS-DEMO-002','Annual inspection passed','demo.admin2',30),
 ('FA-DEMO-002','CUSTODY_CHANGED','IN_STORAGE','ISSUED','ISS-DEMO-001','Issued for range duty','demo.admin1',4),
 ('FA-DEMO-003','REGISTERED','','FA-DEMO-003','REG-DEMO-0003','Added to registry','demo.admin1',480),
 ('FA-DEMO-003','CUSTODY_CHANGED','IN_STORAGE','ISSUED','ISS-DEMO-002','Issued for training course','demo.admin2',2),
 ('FA-DEMO-004','REGISTERED','','FA-DEMO-004','REG-DEMO-0004','Added to registry','demo.admin1',720),
 ('FA-DEMO-004','INSPECTION','','NEEDS_MAINTENANCE','INS-DEMO-004','Slide action sticking','demo.admin2',20),
 ('FA-DEMO-004','MAINTENANCE','NONE','IN_PROGRESS','MNT-DEMO-001','Sent to gunsmith','demo.admin2',18),
 ('FA-DEMO-005','REGISTERED','','FA-DEMO-005','REG-DEMO-0005','Added to registry','demo.admin1',400),
 ('FA-DEMO-005','INSPECTION','','FAIL','INS-DEMO-005','Cracked frame rail found','demo.admin2',15),
 ('FA-DEMO-005','STATUS_CHANGED','ACTIVE','OUT_OF_SERVICE','STS-DEMO-001','Pulled from service pending replacement','demo.admin1',15),
 ('FA-DEMO-006','REGISTERED','','FA-DEMO-006','REG-DEMO-0006','Consignment intake','demo.admin1',365),
 ('FA-DEMO-006','INSPECTION','','PASS','INS-DEMO-006','Inspection passed, reinspection now overdue','demo.admin2',200),
 ('FA-DEMO-007','REGISTERED','','FA-DEMO-007','REG-DEMO-0007','Estate purchase','demo.admin1',900),
 ('FA-DEMO-007','DISPOSAL','ACTIVE','DISPOSED','DSP-DEMO-001','Sold to licensed dealer','demo.admin1',140),
 ('FA-DEMO-008','REGISTERED','','FA-DEMO-008','REG-DEMO-0008','Added to registry','demo.admin1',300),
 ('FA-DEMO-008','INSPECTION','','PASS','INS-DEMO-008','Annual inspection passed','demo.admin2',10);

INSERT INTO firearm_events
    (firearm_id, event_type, previous_value, new_value, event_reference,
     details, performed_by, occurred_at)
SELECT f.firearm_id, e.etype, e.prev, e.newv, e.ref, e.details, u.user_id,
       NOW() - INTERVAL e.d DAY
FROM tmp_fe e
JOIN firearms f ON f.asset_id = e.asset
JOIN users u ON u.username = e.who
WHERE @fe_seeded = 0;

SET @fi_seeded := (SELECT COUNT(*) FROM firearm_issues i
                   JOIN firearms f ON f.firearm_id = i.firearm_id
                   WHERE f.asset_id LIKE 'FA-DEMO-%');

DROP TEMPORARY TABLE IF EXISTS tmp_fi;
CREATE TEMPORARY TABLE tmp_fi (
    asset VARCHAR(50), issued_to VARCHAR(150), d INT, ret_d INT,
    cond VARCHAR(20), irem TEXT, rrem TEXT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_fi VALUES
 ('FA-DEMO-001','Priya Raman',90,89,'GOOD','Range duty','Returned clean'),
 ('FA-DEMO-001','Tomas Herrera',60,59,'GOOD','Training course','Returned clean'),
 ('FA-DEMO-008','Hannah Lindqvist',33,32,'NEEDS_INSPECTION','Precision course','Scope zero shifted'),
 ('FA-DEMO-004','Tomas Herrera',40,38,'DAMAGED','Range duty','Failure to eject, damaged extractor'),
 ('FA-DEMO-002','Priya Raman',4,NULL,NULL,'Issued for range duty',NULL),
 ('FA-DEMO-003','Hannah Lindqvist',2,NULL,NULL,'Issued for training course',NULL);

INSERT INTO firearm_issues
    (firearm_id, issued_to, issued_by, issued_at, returned_at, received_by,
     return_condition, issue_remarks, return_remarks)
SELECT f.firearm_id, i.issued_to, @admin1,
       NOW() - INTERVAL i.d DAY,
       IF(i.ret_d IS NULL, NULL, NOW() - INTERVAL i.ret_d DAY),
       IF(i.ret_d IS NULL, NULL, @admin2),
       i.cond, i.irem, i.rrem
FROM tmp_fi i JOIN firearms f ON f.asset_id = i.asset
WHERE @fi_seeded = 0;

-- ---------------------------------------------------------------------------
-- Notifications
-- ---------------------------------------------------------------------------
DROP TEMPORARY TABLE IF EXISTS tmp_nt;
CREATE TEMPORARY TABLE tmp_nt (
    who VARCHAR(100), ekey VARCHAR(150), ntype VARCHAR(50),
    title VARCHAR(200), msg VARCHAR(1000), etype VARCHAR(50),
    eid VARCHAR(100), d INT, is_read TINYINT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_nt VALUES
 ('demo.admin1','demo-low-stock-9mm-124','LOW_STOCK','Low stock: 9mm JHP','9mm Luger JHP 124gr is below its reorder level (85 of 100).','product','DEMO-AMM-9MM-124',3,0),
 ('demo.admin1','demo-low-stock-solvent','LOW_STOCK','Low stock: Bore Solvent','Bore Solvent 8 oz is below its reorder level (12 of 25).','product','DEMO-CLN-SOLV-8',6,0),
 ('demo.admin1','demo-out-of-stock-12g','OUT_OF_STOCK','Out of stock: 12ga Birdshot','12ga Birdshot #7.5 is out of stock.','product','DEMO-AMM-12G-BIRD',3,0),
 ('demo.admin1','demo-po-pending-1','PURCHASE_ORDER','Purchase order awaiting approval','DEMO-PO-1 is pending approval.','purchase_order','DEMO-PO-1',3,1),
 ('demo.admin2','demo-low-stock-eye','LOW_STOCK','Low stock: Shooting Glasses','Ballistic Shooting Glasses are below their reorder level (8 of 15).','product','DEMO-SAF-EYE',4,0),
 ('demo.admin2','demo-firearm-overdue','FIREARM_INSPECTION','Firearm inspection overdue','FA-DEMO-006 reinspection was due 12 days ago.','firearm','FA-DEMO-006',12,0),
 ('demo.admin2','demo-firearm-failed','FIREARM_INSPECTION','Firearm failed inspection','FA-DEMO-005 failed inspection and is out of service.','firearm','FA-DEMO-005',15,1),
 ('demo.staff1','demo-assign-004','ASSIGNMENT','New stock count assigned','You have been assigned a count of .223 Rem FMJ 55gr.','assignment','DEMO-SC-004',1,0),
 ('demo.staff2','demo-assign-005','ASSIGNMENT','Stock count overdue','Your count of AR500 Steel Gong 8 in is overdue.','assignment','DEMO-SC-005',4,0),
 ('demo.staff3','demo-assign-003','ASSIGNMENT','Stock count in progress','Your safety gear count is due in 2 days.','assignment','DEMO-SC-003',1,1);

INSERT IGNORE INTO notifications
    (user_id, event_key, notification_type, title, message, entity_type,
     entity_id, created_at, read_at)
SELECT u.user_id, n.ekey, n.ntype, n.title, n.msg, n.etype, n.eid,
       NOW() - INTERVAL n.d DAY,
       IF(n.is_read = 1, NOW() - INTERVAL (n.d - 1) DAY, NULL)
FROM tmp_nt n JOIN users u ON u.username = n.who;

-- ---------------------------------------------------------------------------
-- Audit log
-- ---------------------------------------------------------------------------
SET @audit_seeded := (SELECT COUNT(*) FROM audit_logs a
                      JOIN users u ON u.user_id = a.actor_user_id
                      WHERE u.username LIKE 'demo.%');

DROP TEMPORARY TABLE IF EXISTS tmp_audit;
CREATE TEMPORARY TABLE tmp_audit (
    who VARCHAR(100), action VARCHAR(100), etype VARCHAR(50),
    eid VARCHAR(64), descr VARCHAR(500), prev TEXT, newv TEXT, d INT
) DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

INSERT INTO tmp_audit VALUES
 ('demo.admin1','product.create','product','DEMO-AMM-9MM-124','Created product 9mm Luger JHP 124gr',NULL,'sku=DEMO-AMM-9MM-124',118),
 ('demo.admin1','product.update','product','DEMO-AMM-9MM-124','Changed unit price','27.99','29.99',60),
 ('demo.admin1','product.update','product','DEMO-CLN-SOLV-8','Changed reorder level','20','25',45),
 ('demo.admin2','product.deactivate','product','DEMO-ACC-HOLSTER-X','Deactivated discontinued product','active','inactive',30),
 ('demo.admin1','category.create','category','Training Materials','Created category Training Materials',NULL,'Training Materials',115),
 ('demo.admin2','supplier.update','supplier','Keystone Storage Solutions','Updated supplier contact','Nadia F.','Nadia Ferreira',70),
 ('demo.admin1','stock.in','stock_movement','DEMO-GRN-2001','Received 300 units of 9mm FMJ',NULL,'+300',60),
 ('demo.admin1','purchase_order.create','purchase_order','DEMO-PO-3','Created purchase order DEMO-PO-3',NULL,'pending',24),
 ('demo.admin2','purchase_order.approve','purchase_order','DEMO-PO-3','Approved purchase order DEMO-PO-3','pending','approved',23),
 ('demo.admin1','purchase_order.receive','purchase_order','DEMO-PO-3','Received purchase order DEMO-PO-3','approved','received',18),
 ('demo.admin2','purchase_order.cancel','purchase_order','DEMO-PO-4','Cancelled purchase order DEMO-PO-4','pending','cancelled',15),
 ('demo.admin1','assignment.create','assignment','DEMO-SC-002','Assigned stock count to Tomas Herrera',NULL,'PENDING',10),
 ('demo.staff2','assignment.complete','assignment','DEMO-SC-002','Completed stock count, variance -3','IN_PROGRESS','COMPLETED',6),
 ('demo.admin1','customer.verify','customer','rob.calloway@example.com','Verified customer identity','NOT_VERIFIED','VERIFIED',45),
 ('demo.staff1','transaction.create','customer_transaction','RCP-DEMO-0001','Recorded sale RCP-DEMO-0001',NULL,'87.96',40),
 ('demo.admin2','firearm.inspect','firearm','FA-DEMO-005','Inspection failed, cracked frame rail',NULL,'FAIL',15),
 ('demo.admin1','firearm.status','firearm','FA-DEMO-005','Marked out of service','ACTIVE','OUT_OF_SERVICE',15),
 ('demo.admin1','firearm.issue','firearm','FA-DEMO-002','Issued firearm to Priya Raman','IN_STORAGE','ISSUED',4),
 ('demo.admin1','user.create','user','demo.staff3','Created user demo.staff3',NULL,'staff',119),
 ('demo.admin2','user.deactivate','user','demo.staff4','Deactivated user demo.staff4','active','inactive',50);

INSERT INTO audit_logs
    (actor_user_id, action_name, entity_type, entity_id, description,
     previous_value, new_value, created_at)
SELECT u.user_id, a.action, a.etype, a.eid, a.descr, a.prev, a.newv,
       NOW() - INTERVAL a.d DAY
FROM tmp_audit a JOIN users u ON u.username = a.who
WHERE @audit_seeded = 0;

COMMIT;

-- ---------------------------------------------------------------------------
-- Summary and consistency check
-- ---------------------------------------------------------------------------
SELECT 'users (demo)'        AS tbl, COUNT(*) AS n FROM users WHERE username LIKE 'demo.%'
UNION ALL SELECT 'categories',         COUNT(*) FROM categories
UNION ALL SELECT 'suppliers',          COUNT(*) FROM suppliers
UNION ALL SELECT 'products (demo)',    COUNT(*) FROM products WHERE sku LIKE 'DEMO-%'
UNION ALL SELECT 'ammunition_details', COUNT(*) FROM ammunition_details
UNION ALL SELECT 'stock_movements',    COUNT(*) FROM stock_movements WHERE reference_no LIKE 'DEMO-%'
UNION ALL SELECT 'stock_batches',      COUNT(*) FROM stock_batches
UNION ALL SELECT 'purchase_orders',    COUNT(*) FROM purchase_orders WHERE notes LIKE 'DEMO-PO-%'
UNION ALL SELECT 'record_assignments', COUNT(*) FROM record_assignments WHERE notes LIKE 'DEMO:%'
UNION ALL SELECT 'customers',          COUNT(*) FROM customers WHERE email LIKE '%@example.com'
UNION ALL SELECT 'transactions',       COUNT(*) FROM customer_transactions WHERE receipt_number LIKE 'RCP-DEMO-%'
UNION ALL SELECT 'payments',           COUNT(*) FROM customer_payments WHERE payment_reference LIKE 'DEMO-PAY-%'
UNION ALL SELECT 'firearms',           COUNT(*) FROM firearms WHERE asset_id LIKE 'FA-DEMO-%'
UNION ALL SELECT 'firearm_events',     COUNT(*) FROM firearm_events e JOIN firearms f ON f.firearm_id = e.firearm_id WHERE f.asset_id LIKE 'FA-DEMO-%'
UNION ALL SELECT 'firearm_issues',     COUNT(*) FROM firearm_issues i JOIN firearms f ON f.firearm_id = i.firearm_id WHERE f.asset_id LIKE 'FA-DEMO-%'
UNION ALL SELECT 'notifications',      COUNT(*) FROM notifications WHERE event_key LIKE 'demo-%'
UNION ALL SELECT 'audit_logs',         COUNT(*) FROM audit_logs a JOIN users u ON u.user_id = a.actor_user_id WHERE u.username LIKE 'demo.%';

-- Should return zero rows: every demo product's movements sum to its quantity.
SELECT p.sku, p.quantity, COALESCE(SUM(m.quantity_change), 0) AS movement_total
FROM products p
LEFT JOIN stock_movements m ON m.product_id = p.product_id
WHERE p.sku LIKE 'DEMO-%'
GROUP BY p.product_id, p.sku, p.quantity
HAVING p.quantity <> COALESCE(SUM(m.quantity_change), 0);
