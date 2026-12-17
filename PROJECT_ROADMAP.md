# PROJECT ROADMAP - El Paso Firing Range Inventory System

Last updated: 2026-12-02. Status of work is tracked in `PROJECT_PROGRESS.md`.

## 1. Level 1 findings (summary)

Baseline = existing C++17 app: self-hosted HTTP server, JSON API, vanilla-JS UI, SQLite demo DB, untested MySQL driver. Findings are from reading code; nothing was run.

**Keep:** layered architecture, `Database` abstraction, central `addApi()` permission wrapper, parameterized SQL, stock-safe `UPDATE ... quantity + ? >= 0`, snapshot sale items, last-Super-Admin protections, auto-escaping UI, CSP/security headers, ~280-check test suite.

**Existing tables:** roles, permissions, role_permissions, users, categories, suppliers, products, inventory_movements, sales, sale_items, receipts, system_settings.

**Missing:** members, subcategories, member equipment, rentals, report upload/approval, chat, notifications, audit/activity log, profiles/logo management, backup/restore, migrations, Codespaces config, HTTP/MySQL tests.

**Defects/risks:**
| # | Issue | Severity |
|---|---|---|
| 1 | `CMakeLists.txt` line 1 corrupted (stray text before `cmake_minimum_required`); fresh configure should fail | Blocker |
| 2 | `database/mysql/01_schema.sql` starts with `DROP TABLE IF EXISTS` for all tables; re-import wipes data | High |
| 3 | No migration mechanism (only `schemaPresent()` check) | High |
| 4 | MySQL driver never compiled/run; `OPT_RECONNECT` on one connection can drop a transaction silently | High |
| 5 | `hostAllowed()` accepts only 127.0.0.1/localhost, so Codespaces forwarded URLs get 403 | High (Codespaces) |
| 6 | `/api/app-info` is public and returns DB host/name (and demo credentials when demo data is on) | Medium |
| 7 | DB password stored plaintext in `config/database.ini`; no `.gitignore`; CMake `install` copies that file | Medium |
| 8 | Login (100k PBKDF2 iterations, pure C++) runs under the global DB mutex and stalls all requests | Medium |
| 9 | Transaction numbers use `COUNT(*)+1`; collides if two instances share one DB | Medium |
| 10 | `voidSale` reads before its transaction and ignores `changeQuantity` result | Low |
| 11 | Login-attempt map unbounded; username lockout can be abused | Low |
| 12 | Timestamps are local-time strings, no timezone handling | Low |

## 2. System-wide requirements

- Preserve C++ architecture where appropriate. MySQL/MariaDB is the real DB (HeidiSQL). Roles: Staff, Admin, Super Admin.
- Configurable categories and subcategories.
- Member profiles, transaction history, product usage history.
- Member-owned equipment is distinct from company inventory: no stock deduction, not a company product sale.
- Uploaded sales reports never create duplicate sales records.
- Analytics from real DB records: daily, monthly, yearly, overall-to-date.
- Secure management of profile pictures, company logo, product images.
- Security, authorization, validation, data integrity throughout.
- Codespaces is the initial dev/test environment only; it is not permanent production hosting.

## 3. Recommended adjustments to the order

Reasoning is based on what the code actually does today. Levels and numbering are unchanged; items below are *moves or additions inside* the proposed order. All need user approval.

**A. Add Level 2.0 "Prerequisites" before 2.1.** Fix the corrupted `CMakeLists.txt` line, add `.gitignore`, confirm a clean build and that `epfr_tests` passes, and have a MariaDB/MySQL server available. Without a working build and a real server, Level 2 cannot be verified (risk #1, #4).

**B. Pull minimal Codespaces support forward into 2.2.** Make the allowed Host header configurable and add a devcontainer (cmake, g++, libsqlite3-dev, MariaDB, MySQL connector). Reason: the MySQL driver has never run, and Codespaces gives a clean Linux + MariaDB to prove it; risk #5 blocks it otherwise. Level 8.4 keeps the full deployment documentation.

**C. Make the migration runner part of 2.3, and design all future tables in 2.1.** 2.1 produces a reviewed table blueprint (section 5) so later migrations do not conflict. Tables are *created* only in the sub-level that needs them (rule 4: no premature implementation).

**D. Add a minimal `activity_log` table and writer helper in 2.3.** Level 6.2/6.3 notifications and 5.3 approvals need events from earlier modules. Retrofitting event emission into Levels 3-5 later means reopening finished code. Table + helper only; no notification UI before Level 6.

**E. Split Level 3.4.** Member profile CRUD stays in 3.4. The "product usage history" view needs transaction lines linked to members, so it is completed after 4.2 (data source: `sale_items` + `member_id`). 3.4 delivers the profile and an empty-safe history endpoint.

**F. Build one shared secure upload service in 3.3** (magic bytes, size limit, random names, per-purpose folders) reused by product images, member/user profile pictures (7.3) and company logo (7.3). Avoid three upload code paths.

**G. Fix the login/mutex performance issue (risk #8) before Level 6.1.** Chat/notification polling will otherwise contend with the global DB lock. Verify polling load on the single-connection design; consider a connection pool only if measured as necessary.

**H. Keep 8.1 Security Audit last, but carry a security checklist in every sub-level** (CLAUDE.md). Items #6 and #7 are fixed earlier (2.2/2.4) because they involve connection settings anyway.

**I. PDF export (5.1): decide approach first.** No PDF library exists. Options: CSV server-side plus browser print-to-PDF (matches how receipts print today, zero dependency), or add a C++ PDF library (new dependency, needs approval). Default recommendation: print-to-PDF.

## 4. Dependencies

```
2.0 -> 2.1 -> 2.2 -> 2.3 -> 2.4
2.3 (migrations, activity_log) -> every later schema change
3.2 categories/subcategories -> 3.1 product screens (products use category/subcategory)
3.3 upload service -> 3.1 (images), 7.3 (profiles, logo)
3.4 members -> 4.1 (transaction needs member)
4.1 -> 4.2 items -> 4.3 rental/equipment -> 4.4 payment -> 4.5 completion/receipts/history
3.4 usage history view <- 4.2 data
4.5 (finalized sales) -> 5.1 daily report -> 5.2 upload -> 5.3 approval
activity_log -> 5.3, 6.2, 6.3
5.x + 4.x data -> 7.1 analytics -> 7.2 calendar
7.4 redesign touches every page: do last, after features stabilize
8.x covers all; 8.3 tests everything
```
Practical order inside Level 3: 3.2 schema first, then 3.1, then 3.3, then 3.4 (existing categories table is extended, not replaced).

## 5. Proposed database relationships (blueprint, not yet created)

Existing tables are extended with additive migrations; nothing is renamed or dropped.

| Table | Purpose / key relationships |
|---|---|
| `schema_migrations` | applied migration versions (2.3) |
| `activity_log` | user_id -> users, action, entity_type, entity_id, created_at (2.3) |
| `categories` (+ `inventory_type`) and **`subcategories`** (category_id FK, UNIQUE(category_id, name)) | **Built in 3.2** (migration 001). Separate table instead of a `parent_id` self-FK because `categories.name` is globally UNIQUE and SQLite cannot drop that constraint without rebuilding the table; a separate table also lets the same name (e.g. "Pistol") exist under two categories. `products.category_id` stays; `products.subcategory_id` is optional and must belong to that category. |
| `members` | member_no UNIQUE, name, contact, status, photo; no sensitive data beyond need (3.4) |
| `member_equipment` | member_id -> members; description/serial; owned by member, never in `products` (3.4/4.2) |
| `sales` (+ `member_id` nullable FK, optional `transaction_type`) | extends existing sales; do not create a second transactions table (4.1) |
| `sale_items` (+ `line_type`: `stock` / `member_owned` / `rental` / `service`; `product_id` becomes nullable; `member_equipment_id` nullable FK) | only `stock` lines deduct stock and count as product sales (4.2) |
| `rental_assets` (company rental equipment) and `rentals` (asset, member, sale_item, out/in times, status) | decision D3 below (4.3) |
| `payments` (sale_id, method, amount, reference) | needed only if split/partial payments are required; otherwise keep `sales.payment_method` (4.4, decision D4) |
| `daily_reports` (report_date, generated_by, status draft/submitted/approved/rejected, file hash, reviewed_by, reviewed_at) | **UNIQUE** on (report_date, scope) and on file hash; an upload attaches to / reconciles with existing sales, it never inserts sales (5.1-5.3) |
| `chat_conversations`, `chat_messages`, `chat_participants` | (6.1) |
| `notifications` (user_id, type, entity ref, read_at) | generated from `activity_log` events, role-based recipients (6.2/6.3) |
| `users` (+ `photo`, profile fields); `system_settings` (+ `company_logo`) | (7.3) |
| `backups` metadata (optional) | (8.2) |

## 6. Business rules

1. Member-owned equipment: zero stock effect, excluded from company product sales, revenue and top-product reports. A service fee for it is a `service` line and is reported separately.
2. Company stock decreases only for `stock` lines, inside the sale transaction, with an `inventory_movements` row. Voids restore only those lines.
3. Rentals do not consume stock. An asset cannot be rented twice at once; returning closes the rental.
4. Sales, receipts and items are immutable snapshots. Corrections are voids with a reason (already implemented).
5. Report upload is idempotent: duplicate date/file hash is rejected; matching is against existing sales; approval changes report status only.
6. Approval: Staff submit, Admin/Super Admin approve or reject; submitters cannot approve their own report.
7. Analytics count completed, non-voided company sales only, from database rows. Periods: day, month, year, all-time.
8. Staff see only their own history and no purchase prices; Admin sees all operations; Super Admin additionally manages roles, company and DB settings.
9. Members: soft-disable instead of delete when history exists.
10. Permissions are additive new codes; existing codes stay unchanged.

## 7. Decisions

User delegated the choices on 2026-12-02 ("best way, easy to access"). Adjustments A-I in section 3 are approved.

- **D1 Migrations - DECIDED and started (2026-12-02).** The runner (`src/db/Migrator.cpp`) and `schema_migrations` exist and run on startup; first migration is 001. Baseline `schema.sql`/`01_schema.sql` are frozen; all new changes are migrations. Rest of 2.3 (persistence checks, MySQL run) remains. Numbered SQL files in `database/migrations/mysql/` and `.../sqlite/`, a `schema_migrations` table, and a small runner in `db/`. MySQL is primary; SQLite is kept for tests and demo only.
- **D2 MySQL client library - DECIDED: MariaDB C client (`libmariadb`, C API).** Reason: MSYS2 ucrt64 offers `libmariadbclient` and Ubuntu/Codespaces offers `libmariadb-dev`; the JDBC-style Connector/C++ the current code uses is not in MSYS2. It talks to both MySQL and MariaDB. `MySqlDatabase.cpp` (about 110 lines) is rewritten in 2.2 behind the same `Database` interface; the CMake option and `driver = mysql` config stay the same.
- **D3 Rental assets:** separate `rental_assets` table (default, decided at 4.3 unless changed).
- **D4 Payments:** keep a single method per sale (current); revisit at 4.4 only if split payments are needed.
- **D5 PDF:** browser print-to-PDF plus server CSV (default); revisit at 5.1.

## 8. Technical risks and compatibility

- Two schema dialects (SQLite and MySQL) double migration work; keep SQL portable and test both.
- MySQL `DECIMAL` is read as text and converted to cents; keep conversions in `Row::cents`.
- `sale_items.product_id` is `NOT NULL` with an FK today; making it nullable is a schema change that needs care on both engines (SQLite needs a table rebuild).
- Single DB connection and global mutex: fine for one store, a bottleneck for chat polling and many users. Measure before changing.
- Hand-written HTTP server: no TLS, no keep-alive. Codespaces/HTTPS termination is handled by the platform proxy; do not expose to a network without a reverse proxy.
- Sessions are in memory: lost on restart, not shared across instances.
- Codespaces: ephemeral storage and sleeping environments. Keep data in a database that is backed up; do not treat it as production.
- Existing records in `data/epfr_demo.db` are demo data. Confirm before any reset; `--reset-demo` deletes the SQLite file.
- The Windows build was compiled with MSYS2/MinGW (artifacts present) but runtime behavior of the Windows-specific code is unverified.
