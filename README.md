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

### Migration 036 and administrative lists

Migration 036 adds indexes for notification history, notification reference
checks, member type and name, and supplier status and name. It changes no
customer records. Before upgrading a MariaDB installation, verify a 035
backup, stop writers and allow time and disk space for index creation.
Apply [036_admin_list_indexes.sql](database/migrations/mysql/036_admin_list_indexes.sql)
with the migration account on a matching 035 schema. Verify all four indexes
and record version `036` in `schema_migrations` after success. MariaDB may
commit each statement independently. If interrupted, inspect existing index
definitions and complete only missing statements before recording the version.
Keep DDL privileges off the application account. Do not rerun the baseline
schema. The SQLite demo migrator applies its matching script on startup.

The member, walk-in, supplier and notification endpoints accept positive
`page` and `page_size` values. The default page size is 15 and the maximum
is 100. Paged responses include the filtered total and clamp the requested
page to the last available page. Without either parameter, customer and
supplier lists stay complete and notifications retain the latest 200.
For notifications use `filter=unread` with paging to reach older unread
items, or `filter=preview` without paging for the latest eight. The unread
count covers all notices for the signed-in account.

## Access and recovery

Passwords use PBKDF2-SHA256 with 600,000 iterations. Legacy hashes upgrade on
successful login. Sessions expire after 30 minutes idle or eight hours total.
Super Admin can review the latest 100 security and audit events under
**System Settings → Audit log** or via `GET /api/settings/audit`. Successful
sign-ins and sign-outs use `sign_in_log`. The audit log includes API denials,
credential failures, authenticated writes and customer photo authorizations.
Actor 0 means unauthenticated. A routine anonymous session check is excluded.
For account and role actions, # identifies the affected account or role.
Each permission added or removed has a separate GRANT or REVOKE event.
The log uses registered route patterns and excludes raw request content.

Authenticated database writes and audit entries commit together. An audit
storage failure blocks the write with HTTP 503. Denied access stays denied
even when recording fails. In this case check server stderr for the
sanitized event and the response for `X-EPFR-Audit: failed`. Arrange
protected collection of stderr if durable fallback records are required.

Database connection configuration lives outside SQL. Its INTENT event must
be saved before writing the file. A SAVED event confirms completion. If
completion logging fails, verify the configuration before retrying.
File operations and session changes cannot be rolled back by SQL.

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

### Automated offline backup and disaster recovery

Use [the backup runbook](BACKUP_RECOVERY.md) to create, verify, schedule or
stage encrypted recovery sets. These include the configured local database,
uploads, reports and chat attachments. Scheduling is opt-in. The standalone
MariaDB procedure below is also used when recovering a staged SQL set.

### Verified database recovery

Use Python 3.11+ and matching MariaDB 13.0 client tools. This workflow targets
local `inventory_db` on 127.0.0.1:3306, the 38 InnoDB tables through migration
036 and 49 foreign key columns. Intact 035 sets remain supported on a
matching 035 schema. Review these expectations before adding
migrations. Stop EPFR and all other writers for the entire operation.

1. Run `python tools/local_backup.py`. Keep the timestamped SQL, SHA-256 and
   JSON manifest together under `data/backups` and in a separate protected
   backup location. The manifest records the dump hash, schema fingerprint,
   migration versions, row counts and a separate fingerprint of source row
   contents. These checks scan all tables. The normal account needs read access
   to every application table. Protect the files against modification.
   Checksums cannot authenticate a set of files replaced together.
2. For recovery, use only trusted sets generated by this version. Keep the
   same dump tool version for reproducible SQL. Allow room for the staging
   database, safety backup and temporary verification exports. Older SQL
   files without a manifest require isolated administrator recovery. Never
   substitute a manifest from another backup.
3. Run `python tools/local_backup.py --restore epfr-TIMESTAMP.sql --admin-file PATH`
   with a private MariaDB client file. Confirm the database name only after
   checking the target. The restore administrator needs full metadata
   visibility, database creation and removal, temporary user and grant
   management, dump access and cross-schema table rename privileges.
   Keep these privileges separate from the application account.
4. The utility loads the SQL with a temporary account restricted to a new
   staging database. It checks tables, schema, migrations, row counts,
   orphaned references and a fresh SQL export against the backup. It
   verifies a safety backup before switching tables with one multi-table
   rename. A second verification checks the destination before cleanup.
   Restart only after verified success and a check of expected business records.

**If recovery stops**, keep writers offline. Preserve the safety backup and
the reported recovery schema names. A failed post-switch check triggers
a reverse rename and verification of the original contents. If a switch or
rollback is uncertain, have a database administrator inspect both schemas
and verify the target before any retry or cleanup. A process interruption
can also leave a temporary staging account or schema for administrator review.

Missing or incompatible targets, extra tables, triggers visible to the
administrator and cross-database references need separate recovery. This
procedure covers application tables only. Back up uploads, reports, chat
attachments, configuration and any custom database objects separately.

Run the offline control-flow tests with
`python -B -m unittest discover -s tests -p test_local_backup.py`.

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

