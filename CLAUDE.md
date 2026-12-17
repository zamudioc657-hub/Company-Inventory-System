# CLAUDE.md - El Paso Firing Range Inventory System

Permanent instructions. Keep this file short. Details live in the other two files.

## Before every task
1. Read `PROJECT_ROADMAP.md` (what and why) and `PROJECT_PROGRESS.md` (where we are).
2. Work only on the sub-level named by the user. Do not start future sub-levels.
3. List missing prerequisites before coding. If one blocks the task, stop and report it.
4. After finishing: run the relevant tests, update `PROJECT_PROGRESS.md`, then stop and wait for approval.

## Architecture (keep it)
- C++17, CMake. Layers: `controllers/` -> `services/` -> `repositories/` -> `db/Database` interface. Plus `core/`, `http/`, `config/`, `app/`, `models/`.
- Business rules go in services, SQL only in repositories, HTTP only in controllers. New routes use `addApi()` in `ApiContext.cpp` (login, permission, DB lock, error mapping).
- Frontend: plain ES modules in `web/js/pages/`, `html` tagged template (auto-escapes). No build step, no frameworks, no inline scripts (CSP is `default-src 'self'`).
- Database: MySQL/MariaDB is the real engine (managed with HeidiSQL). SQLite stays for tests and the no-server fallback. Do not add a third engine or an ORM.
- Add a new file to `CMakeLists.txt` `EPFR_SOURCES` when you create one.

## Coding standards
- Match existing style and naming. Prefer extending existing classes to adding parallel ones. No duplicate tables, endpoints or helpers: search first.
- Money is integer cents in code, `DECIMAL(12,2)` in the database. Never use floating point for totals.
- Keep functions small. Comments explain why, not what. No dead code.
- UI: use the existing CSS classes and CSS variables (needed for the Level 7 theme work). No hard-coded colors in new code.

## Security (every task)
- Every endpoint declares a permission. Check it server-side; hiding a button is not authorization.
- All SQL is parameterized. Only whitelisted identifiers reach `ORDER BY`.
- Validate and length-limit all input in the service layer (`validate::`). Reject, do not silently fix.
- Uploads: check magic bytes, size limit, random server-side names, never trust client file names or MIME types.
- Never log or return password hashes, DB credentials, or session tokens. Error messages shown to users must not leak SQL or paths.
- No credentials in source, docs, tests, or committed config. Use `config/database.ini` (local, git-ignored) or the `EPFR_DB_PASSWORD` environment variable.
- Do not expose member personal data beyond what the role needs.

## Database integrity
- Schema changes only through versioned migrations (see roadmap, decision D1). Never edit an applied migration.
- Migrations must be non-destructive: no `DROP`/`TRUNCATE`/bulk `DELETE` on existing data without explicit user approval.
- Use foreign keys, `NOT NULL`, `UNIQUE` and `CHECK` where the rule is a data rule. Multi-table writes run in one `DbTransaction`.
- Stock changes only via `changeQuantity()` plus an `inventory_movements` row. Sales/history rows are snapshots; never rewrite them.
- Member-owned equipment never touches company stock and never counts as a company product sale.
- Imported/uploaded reports must be idempotent (no duplicate sales records).
- Both drivers must keep working: use portable SQL, test on SQLite and MySQL/MariaDB.

## Compatibility
- Do not break existing API paths, permission codes, or stored data. Add, do not rename. Deprecate first, remove later with approval.
- Windows (MSYS2/MinGW or MSVC) and Linux (Codespaces) must both build. No platform-only code outside `#ifdef`.
- Server still binds to 127.0.0.1 unless the user approves a change.

## Testing
- Add checks to `tests/run_tests.cpp` for every new service rule and repository query. Run `build/epfr_tests` before and after changes.
- Test permission denial, bad input, and the failure path, not only the happy path.
- Verify UI changes in a browser. Say plainly what was and was not verified; never claim "works" from reading code.
- MySQL changes must be run against a real MariaDB/MySQL server before being marked verified.

## Scope and safety
- Do not modify unrelated code, reformat files, or refactor "while here".
- Ask before: deleting or overwriting files/data, dropping tables, changing the schema outside a migration, changing ports/hosts, adding a dependency.
- Do not put real member data, passwords, keys or credentials in docs, tests, or sample data. Use fictional values.
- Keep documentation concise.
