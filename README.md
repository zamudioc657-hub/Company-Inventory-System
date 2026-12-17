# EPFR Inventory

Run **build_and_run.bat** from this folder on Windows. Close any running EPFR
instance before rebuilding. The local installation uses MariaDB on 127.0.0.1:3306,
database `inventory_db`, with demo seeding disabled. Open http://127.0.0.1:8765
while the server is running. Do not import the destructive baseline over this database.

## Build and test

Use MSYS2 UCRT64 with MinGW, CMake, SQLite and MariaDB Connector/C.
The default MariaDB installation path is C:/Program Files/MariaDB 13.0.
Override it with -DMARIADB_ROOT if necessary.

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DEPFR_WITH_MYSQL=ON
cmake --build build -j 4
ctest --test-dir build --output-on-failure
node --test tests/notifications.test.mjs
```

For a clean build, replace `build` in all three CMake/CTest commands with a
new directory such as `build/clean-check`. The notification tests require Node.js.
On 2026-12-17 the clean build passed 830 C++ checks and two Node tests.
A separate HTTP smoke test verified login, session access and logout on
isolated MariaDB 13.0.2. Full HTTP and Oracle MySQL coverage remain unverified.

**Data loss warning** — `database/mysql/01_schema.sql` selects
`epfr_inventory` and drops tables even if another database was initially
selected. Use it only on a fresh disposable server for testing.

On 2026-12-17, a separate integration check against MariaDB 13.0.2 verified
the C++ driver, migrations 001–035 on a fresh schema, category CRUD, commit,
rollback and persistence across two server restarts. Both migration reruns
applied zero changes. This check is separate from CTest and did not test Oracle MySQL.

The private config/database.ini selects the database. Keep it out of version
control. For another install, start with config/database.ini.example and provision
a fully migrated schema separately. The app account has no DDL privileges.
Apply future schema changes with a migration account and record the versions
in schema_migrations before launching. The SQLite demo is for isolated tests.

## Access and recovery

Passwords use PBKDF2-SHA256 with 600,000 iterations. Legacy hashes upgrade on
successful login. Sessions expire after 30 minutes idle or eight hours total.
The Super Admin can read the last 100 authenticated write events at
GET /api/settings/audit. Login and logout events use sign_in_log.

The login and profile responses show only the database engine. API writes
require the `X-EPFR: 1` header. Keep the server on loopback.

Only the current company logo can be public under `/uploads/`. Existing
files stay in data/uploads. Never expose that directory through a static
server or proxy. The application checks current database references and
permissions on each request. Member photos require members.view and
walk-in photos require sales.create. Catalog images require the corresponding
view permission. Staff avatars require sign-in. Chat group pictures require
chat.use and membership for private groups. Shared references require all
applicable permissions. Unlinked files are denied except for session-bound
upload previews (last 512 across the process). Re-upload unsaved previews
after a restart or eviction. Only application-style PNG, JPG, GIF and WebP
filenames with matching signatures up to 2 MiB are served. Keep documents
in their dedicated authenticated workflows. File size and signature
checks do not verify complete file contents.

Run `python tools/local_backup.py` with Python 3.11 or later to create a local
database dump and checksum under data/backups. Protect this directory. Back up
uploaded files, chat attachments, reports and configuration separately.
To restore a trusted EPFR dump, close the app first and run
`python tools/local_backup.py --restore epfr-TIMESTAMP.sql --admin-file PATH`
with a private MariaDB client file. The tool checks the checksum and creates a
fresh backup before overwriting tables. SQL restore is not atomic. Do not use
this tool for the previous application's database.

If a restore fails after SQL import starts, earlier changes may persist.

1. Keep EPFR and other writers stopped. Save the error and the exact
   `Backup saved` path printed by the failed attempt. Preserve that SQL file
   and its matching `.sha256` outside the working directory as well.
2. To return to the pre-import state, run the restore command above from the
   project root using that safety backup's filename and the private client
   file. Confirm `inventory_db` only after checking the target (127.0.0.1:3306).
   Each retry creates another backup that may contain partial data.
3. If the database or `admin_audit` is missing, the mandatory safety backup
   blocks restore. Stop and have a database administrator recover the trusted
   dump in an isolated instance before replacing any live data.
4. Check for successful completion and compare table counts and known records
   with the expected state before restarting EPFR.

## What is inside

| Module | What it does |
|---|---|
| Dashboard | Totals, low/out-of-stock counts, daily/weekly/monthly sales, top sellers, stock by category. Date filter at the top. |
| Inventory | Add, edit, archive/restore, delete products. Search, filter, sort. Stock in/out/set with a reason. Full stock-movement history. Product image upload. |
| Categories / Suppliers | Add, edit, delete (blocked or archived when in use). |
| Sales / Transactions | Pick products, check the cart, confirm, done. Stock is deducted automatically. |
| Sales History | Every transaction, filters, void (puts the stock back). |
| Receipts | Auto-generated, printable, reprintable. Uses the company details from System Settings. |
| Reports & Analytics | Sales and inventory reports, print and CSV export. |
| User Management | Accounts and a roles/permissions table. |
| System Settings | Company and receipt details, database connection. |

Roles: **Staff** (sell, look up stock, own history), **Admin** (everything day-to-day,
reports, staff accounts), **Super Admin** (also roles, company settings, database).

## The logo

Copy the company logo to `web/assets/logo.png` (`.jpg`, `.svg` or `.webp` also work)
and refresh. It shows on the login page, the top bar and the receipts. Until then a
placeholder is shown.

## Company and receipt details

The address, phone, e-mail, website and tax ID are placeholders on purpose. Sign in as
Super Admin and fill them in under **System Settings > Company & receipt**; the preview
beside the form shows how the receipt will look.

