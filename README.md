# Company Inventory System

A desktop-based inventory management application designed to help a company manage, organize, and monitor its inventory, products, and stock-related operations.

## About the Project

The **Company Inventory System** is a desktop application currently under development. The project aims to provide a centralized system for managing inventory records and simplifying day-to-day inventory operations.

The application is being developed using C++ and MariaDB, with plans for a modern desktop user interface built using HTML, CSS, and JavaScript through Microsoft WebView2.

This project is intended for internal company use and is not intended for public distribution.

## Technology Stack

| Technology | Purpose |
|---|---|
| C++20 | Core application development and backend logic |
| CMake | Build configuration and project management |
| MariaDB | Relational database management |
| MariaDB Connector/C++ | Database connectivity from C++ |
| HeidiSQL | Database administration and management |
| HTML | User interface structure |
| CSS | User interface styling |
| JavaScript | User interface behavior and frontend logic |
| Microsoft WebView2 | Embedding a web-based interface into a native Windows desktop application |
| Visual Studio Code | Development environment |
| GitHub Desktop (No Git) | Version control and project collaboration |

## Current Development Status

<em>This project is actively under development. The features listed below reflect the development progress and planned direction of the project.</em>

### Completed / Initial Setup

- [x] C++20 project configuration
- [x] CMake build system setup
- [x] Initial wxWidgets desktop application prototype
- [x] Initial application window and layout
- [x] Basic button interaction test
- [x] MariaDB Connector/C++ configuration in CMake
- [x] Separate database connection test executable setup
- [x] Category management (search, add, edit, deactivate, and product counts)
- [x] Supplier management and product supplier selection
- [x] Atomic stock movements (stock in, stock out, and count adjustments)
- [x] Inventory dashboard summaries, stock valuation, alerts, and recent activity
- [x] Native authentication with hashed passwords, process-local sessions, and role permissions

### In Progress / Planned

- [x] Migration from wxWidgets to Microsoft WebView2
- [x] HTML, CSS, and JavaScript frontend
- [x] C++ and JavaScript communication bridge
- [x] MariaDB database integration with application functionality
- [x] Database-driven roles and backend permission enforcement (Super Admin, Admin, Staff / Operator)
- [x] Role-specific navigation for implemented pages
- [x] Existing inventory dashboard for Admin, plus business record review
- [x] Super Admin system overview, account control, access review, and role permissions
- [x] Database diagnostics, persistent Windows-user preferences, and account profile view
- [x] Role-based landing destinations; Admin uses the existing inventory dashboard
- [x] Business record review, filtered search, details, and active/inactive status
- [x] Transaction date, type, product, reference, and recorded-user filtering
- [x] Report overview, CSV export, and print
- [x] User management and role / permission control
- [x] Access review
- [x] Audit logging
- [x] Individually tracked firearm registry with custody, status, inspection, maintenance, transfer, and disposal history
- [x] Firearm inspection and maintenance controls: inspection schedule and result, maintenance status, an `OUT_OF_SERVICE` status, and a permission-gated clearance that must be recorded before a withheld firearm can be issued
- [x] Customer management with verification and membership records, sales/service/rental receipts, payment status, refunds, cancellations, and staff attribution
- [x] Backup, recovery, and system health monitoring
- [x] System configuration (general company display name)
- [x] Application diagnostics logging
- [x] My Account and logout for every role
- [x] Inno Setup installer definition and deployment instructions

## User Roles and Site Map

The application has three user roles. Each role has its own site map covering its screens and main purpose. The numbering below follows the site map diagrams.

### Super Admin

**Main purpose:** Oversee system-wide access, security, data protection, configuration, and system health.

| Section | Screens |
|---|---|
| 1.0 Super Admin Login | |
| 2.0 System Overview | |
| 3.0 Access & Account Control | 3.1 User Accounts, 3.2 Roles & Permissions, 3.3 Access Review |
| 4.0 System Protection & Records | 4.1 Audit Log, 4.2 Backup & Recovery, 4.3 System Health |
| 5.0 System Configuration | 5.1 General Settings, 5.2 Database Settings, 5.3 System Preferences, 5.4 Work Assignments, 5.5 Firearm Registry |
| 6.0 Super Admin Account | 6.1 My Account, Notifications, 6.2 Logout |
| 7.0 Business Operations | 7.1 Customer & Range Transactions, 7.2 Inventory Movements and Transactions |

### Admin

**Main purpose:** Oversee business records, review activity, manage authorized accounts, and perform administrative responsibilities.

| Section | Screens |
|---|---|
| 1.0 Admin Login | |
| 2.0 Admin Dashboard | |
| 3.0 Business Records Management | 3.1 Review Record, 3.2 Search Records, 3.3 Review Record Details, 3.4 Manage Record Status |
| 4.0 Customer, Transaction & Report Review | 4.1 Inventory Transaction Records, 4.2 Customer & Range Transactions, 4.3 Report Overview, 4.4 Print & Export |
| 5.0 User & Business Administration | 5.1 User Management, 5.2 Supplier Records, 5.3 Category Records, 5.4 System Settings, 5.5 Work Assignments, 5.6 Firearm Registry, 5.7 Stock Movements |
| 6.0 Account & Session | 6.1 My Account, Notifications, 6.2 Logout |

### Staff / Operator

**Main purpose:** Perform assigned daily tasks, access authorized records, and complete permitted transactions.

| Section | Screens |
|---|---|
| 1.0 Staff Login | |
| 2.0 Staff Dashboard | |
| 3.0 Assigned Work & Record | 3.1 View Assigned Records, 3.2 Search Records, 3.3 Review Record Details, 3.4 Complete Authorized Tasks |
| 4.0 Records & Reports | 4.1 Assigned Work Summary, 4.2 Completed Work Summary, 4.3 Permitted Transaction History, 4.4 Relevant Inventory Records, 4.5 Print & Export |
| 5.0 Account & Session | 5.1 My Account, Notifications, 5.2 Logout |

Section 4.0 is implemented by `frontend/pages/staff-reports.html` and
`frontend/js/staff-reports.js` (permission `staff.reports.view`, granted by
migration 010). Sections 4.1–4.4 are the four report types on that single page;
4.5 is its CSV export and print actions. Every Staff report is limited to the
work and records assigned to the signed-in Staff user.

<em>Note: The Admin site map labels section 6.0 only as "6.0"; its name ("Account & Session") is inferred from its children and the Staff map.</em>

## Project Architecture

The planned application architecture separates the user interface, application logic, and database operations.

```text
User Interface
    HTML
    CSS
    JavaScript
        |
        | WebView2 Communication Bridge
        v
C++ Desktop Application
    Desktop Host
    Application Services
    Domain Logic
    Data Access Layer
        |
        v
    MariaDB Database
```

### Architecture Components

- **Frontend:** HTML, CSS, and JavaScript will be used to build the desktop application's interface.
- **Desktop Host:** C++ and Microsoft WebView2 will host the frontend inside a native Windows desktop application.
- **Application Layer:** Handles workflows, validation, and business logic.
- **Domain Layer:** Contains the application's core entities and business rules.
- **Data Access Layer:** Handles database connections, queries, and database operations.
- **Database:** MariaDB will store the application's inventory and related records.

## Development Environment

The project is currently intended to be developed and built on Windows.

### Prerequisites

- Windows 10 or Windows 11
- Visual Studio 2022 with C++ development tools (MSVC)
- CMake 3.27 or later
- Visual Studio Code
- Git
- MariaDB Server
- HeidiSQL
- MariaDB Connector/C++
- Microsoft Edge WebView2 Runtime
- Microsoft Visual C++ 2015-2022 Redistributable (x64)

## Project Structure

The repository is organized to accommodate the application's frontend, backend, database, and development files.

```text
Company-Inventory-System/
├── database/
│   └── migrations/
├── docs/
├── frontend/
│   ├── assets/
│   ├── css/
│   ├── js/
│   └── index.html
├── include/
│   ├── application/
│   ├── data/
│   ├── domain/
│   └── ui/
├── src/
│   ├── application/
│   ├── data/
│   ├── ui/
│   ├── main.cpp
│   └── db_test.cpp
├── tests/
├── CMakeLists.txt
└── README.md
```

<em>Note: The directory structure above represents the intended organization of the project and may change as development progresses.</em>

## Build and Development

Configure CMake with the extracted WebView2 SDK and MariaDB Connector/C++
installation directories, then build the application and tests from a
PowerShell prompt:

```powershell
cmake -S . -B build `
  -DWEBVIEW2_PACKAGE="C:\path\to\Microsoft.Web.WebView2" `
  -DMARIADB_CPP_DIR="C:\Program Files\MariaDB\MariaDB C++ Connector 64-bit"
cmake --build build --config Release --target InventoryPrototype provision_admin unit_tests
ctest --test-dir build -C Release --output-on-failure
```

The installer definition expects these Release outputs under `build\Release`.

### Database integration tests

The unit tests use in-memory repositories. They cover the firearm issuance and
return lifecycle rules (issuing a firearm that is already issued, in repair,
LOST, or disposed; unknown, repeated, or invalid returns; transferring or
disposing an issued firearm; reissuing after a good or damaged return; and a
recovered LOST firearm staying LOST), but they cannot prove the MariaDB
transactions, row locks, or triggers behave. Concurrency, transaction rollback,
duplicate SKUs, last-Super-Admin protection, live permission changes and the
firearm workflow are therefore also tested against a real MariaDB server:

```powershell
cmake --build build --config Release --target integration_tests
.\tests\integration\run-integration-tests.ps1
```

The script needs a MariaDB Server installation (`-MariaDbDir` if it is not under
`Program Files`). It starts a temporary server with an empty data directory,
applies all migrations, runs the tests and removes it. Your own databases are
not touched.

The firearm integration tests cover simultaneous issuance of one firearm
(exactly one succeeds), simultaneous return of one issuance, issue-versus-
disposal and return-versus-transfer races, the one-open-issuance-per-firearm
unique key and its triggers, foreign-key failures, and rollback of the issue,
return and registration transactions when a later step fails. They also
cover the out-of-service controls: a failed inspection or damaged return
withdraws the firearm, issuance is refused by both the service and the
repository until clearance is recorded, clearance is refused before
maintenance completes and a passing inspection exists, and an overdue
inspection blocks issuance.

The [Windows CI workflow](.github/workflows/windows-ci.yml) builds the
application and runs both test suites on pull requests and pushes to `main`.

### Database Setup

The MariaDB schema is managed by the ordered SQL files in
[`database/migrations/`](database/migrations/). Apply migrations 001 through
021 in numerical order with the MariaDB/MySQL client. For example, from
Command Prompt at the repository root:

```cmd
mysql -u your_admin_user -p < database\migrations\001_initial_scheme.sql
```

Migration 019 contains `DELIMITER` directives for its triggers. `DELIMITER` is
understood only by the MariaDB/MySQL command-line client, not by the MariaDB
server itself or by Connector/C++, so apply migration 019 with the MariaDB
client using input redirection, for example:

```cmd
mysql -u your_admin_user -p < database\migrations\019_firearm_issuance_returns.sql
```

Do not pass the file as a single prepared statement through Connector/C++.
Migration 001 creates the `inventory_db` database, its initial inventory
tables, and the `schema_migrations` tracking table. Each migration records its
version and name only after its SQL has completed. The version is unique, so
re-running the scripts does not create duplicate tracking records; the SQL
migrations are also guarded where possible.

For an existing installation without `schema_migrations`, re-apply migration
001, then apply migrations 002 through 021 in order. The existing-object
guards let migration 001 create the tracking table without replacing tables
that are already present.

On application startup, the database connection checks the tracking table
against all known migrations. It reports missing migration filenames and
stops before opening the application if the database is outdated, if tracking
is missing or inconsistent, or if the database contains a migration version
unknown to this application. The application does not apply schema changes
automatically.

To inspect the applied migration ledger directly:

```sql
SELECT version, migration_name, applied_at
FROM schema_migrations
ORDER BY version;
```

### Authentication setup

Apply migrations 001 through 021, in order. Migration 010 installs the Staff
assignment workflow, migration 011 adds before-and-after values to audit
records, migration 012 installs purchase-order management, and migration 015
adds the persistent in-app notification center. Migration 016 adds optional
ammunition-specific product details without adding ammunition columns to the
general product catalog. Migration 017 adds individually tracked firearm
records, accountability events, and the Admin/Super Admin permission.
Migration 018 adds customer, membership and identity-verification metadata,
range sale/service/rental records, payment/refund history and the
`customers.manage` permission.
Migration 019 adds the firearm issuance and return workflow: each issuance
records the staff member issued to, the issuing user, the issue date, and
remarks, and each return records the receiving user, return condition, and
remarks, while custody moves between IN_STORAGE, ISSUED, and IN_REPAIR.
The recipient is stored as a name only; it is not a verified user or customer
account reference, so the application does not currently enforce recipient
authorization (see
[`docs/ROLE_PERMISSION_MATRIX.md`](docs/ROLE_PERMISSION_MATRIX.md)).

**Fresh installation:** apply every migration, 001 through 021, in order, to
an empty server. The tracking table is created and populated as the migrations
complete.

**Upgrading an existing installation:** applying only the new files is not
enough to know the database is current. For a database that predates migration
tracking, re-apply 001 to create the tracking table, then apply the migrations
for the existing schema and any newer migrations in numerical order. Migration
010 requires
004 to have run first, since it adds rows to `permissions` and
`role_permissions`. It also removes grants from Staff, so Staff users must sign
out and back in afterwards.

Migrations 003 through 021:
[`003_authentication.sql`](database/migrations/003_authentication.sql),
[`004_roles_permissions.sql`](database/migrations/004_roles_permissions.sql),
[`005_audit_logging.sql`](database/migrations/005_audit_logging.sql),
[`006_system_administration_permissions.sql`](database/migrations/006_system_administration_permissions.sql),
[`007_general_system_settings.sql`](database/migrations/007_general_system_settings.sql),
[`008_role_permission_alignment.sql`](database/migrations/008_role_permission_alignment.sql),
[`009_super_admin_sitemap.sql`](database/migrations/009_super_admin_sitemap.sql),
[`010_staff_assignments.sql`](database/migrations/010_staff_assignments.sql),
[`011_audit_change_tracking.sql`](database/migrations/011_audit_change_tracking.sql),
[`012_purchase_orders.sql`](database/migrations/012_purchase_orders.sql),
[`013_stock_count_history.sql`](database/migrations/013_stock_count_history.sql),
[`014_product_batches.sql`](database/migrations/014_product_batches.sql),
[`015_notifications.sql`](database/migrations/015_notifications.sql),
[`016_ammunition_inventory.sql`](database/migrations/016_ammunition_inventory.sql),
[`017_firearm_registry.sql`](database/migrations/017_firearm_registry.sql),
[`018_customer_transactions.sql`](database/migrations/018_customer_transactions.sql),
[`019_firearm_issuance_returns.sql`](database/migrations/019_firearm_issuance_returns.sql),
[`020_firearm_inspection_service_controls.sql`](database/migrations/020_firearm_inspection_service_controls.sql),
and [`021_ammunition_issuances.sql`](database/migrations/021_ammunition_issuances.sql).

Migration 021 adds ammunition issuance records: `ammunition_issuances` (one row per issuance, linked to the product, the stock-out movement, the issuing employee, and, optionally, a customer and customer transaction) and `ammunition_issuance_batches` (the batches, in rounds, that fulfilled it, so one issuance can span several FEFO batches). A `CUSTOMER` issuance requires a customer; a `RANGE_CONSUMPTION` issuance may have none. The `record_stock_movement` action writes to them when a stock-out of an ammunition product includes `issuanceType` (`CUSTOMER` or `RANGE_CONSUMPTION`), with `customerId` (required for `CUSTOMER`) and optional `transactionId`, plus the signed-in `sessionToken`. The issuing employee is taken from the session, never from the page, and batches are always chosen by the backend using FEFO (earliest expiry first, expired batches skipped). The issuance, its batch rows, the stock movement and the stock deduction are saved in one transaction, and issuance is refused for non-ammunition products and for stock that is not tracked in a batch. There is no screen for this yet.

Migration 017 creates a separate firearm registry: each firearm has a unique
asset ID and serial number, and registration, custody, status, inspection,
maintenance, transfer, and disposal events are retained per asset. Firearm
actions are restricted to Admin and Super Admin; Staff cannot access the
registry or change ownership, registration, or disposal data.
The migration does not convert product quantities into firearms or import
existing records. Before operational use, manually reconcile each firearm
against its physical serial marking and applicable ownership, licensing,
inspection, storage, transfer, and disposal requirements; the application
stores references and history but does not verify legal compliance.

Migration 019 adds the firearm issuance and return workflow on top of the 017 registry. The `firearm_issues` table records each issuance (issued-to staff member, issuing user, issued-at timestamp, remarks) and each return (returned-at timestamp, receiving user, return condition, return remarks). Database triggers keep exactly one active (not-yet-returned) issuance per firearm, so custody moves only through the issue/return workflow: IN_STORAGE → ISSUED on issue, and ISSUED → IN_STORAGE (GOOD) or IN_REPAIR (otherwise) on return. Direct custody changes to ISSUED are rejected by the backend; use `issue_firearm` and `return_firearm` instead. Transfer and disposal are likewise rejected — in the service layer, again under the firearm row lock in the repository, and by disabling the Transfer/Dispose buttons in the firearm details dialog — while custody is ISSUED, until the outstanding issuance has been recorded as returned.

Migration 020 adds firearm inspection and maintenance controls on top of the
registry. Each firearm now carries its last inspection date, next scheduled
inspection date, last inspection result (`PASS`, `FAIL`, `NEEDS_MAINTENANCE`),
the inspecting user (the signed-in user who recorded it), maintenance status
(`NONE`, `PENDING`, `IN_PROGRESS`, `COMPLETED`), maintenance completion date,
and whether it is cleared for service, who cleared it and when. It also adds
the `OUT_OF_SERVICE` asset status and a `CLEARANCE` history event.

A firearm is withdrawn from service automatically when an inspection result is
`FAIL` or `NEEDS_MAINTENANCE`, when maintenance is recorded as `PENDING` or
`IN_PROGRESS`, or when it is returned `DAMAGED` or `NEEDS_INSPECTION`. It can
also be set `OUT_OF_SERVICE` by hand (a reason is required). While a firearm
is out of service, or its next inspection date has passed, the service layer
and the repository (under the firearm row lock) both refuse to issue it, and
the **Issue firearm** button is disabled. It can only return to `ACTIVE`
through **Clear for service**, which needs the new `firearms.clear_service`
permission (granted to Super Admin and Admin by default, never to Staff),
completed maintenance, and a passing inspection recorded after the failure or
maintenance. Setting the status to `ACTIVE` directly is rejected. Inspection
dates are not checked automatically in the background: an overdue firearm
stays `ACTIVE` but cannot be issued and is flagged **Overdue** in the registry.
Existing firearms are migrated as cleared for service; their last inspection
date and inspector are carried over from past inspection events (the historical
inspection result was never recorded and shows as not recorded).

Migration 018 creates a separate Customer Management workflow. For an
existing database, apply this migration manually after 017:

```cmd
mysql -u your_admin_user -p < database\migrations\018_customer_transactions.sql
```

Customer
profiles hold basic contact details, membership state, and an identification
check status/method/reference; they do not store identity-document numbers,
images, or copies. Sale, range-service, and equipment-rental transactions have
their own receipt number, amount, lifecycle status and responsible staff
member. Payments and refunds are separate ledger entries; pending payments can
be completed, failed or voided, and refunds cannot exceed completed,
unrefunded payments. Admin and Super Admin have access; Staff are denied even
if a permission is manually forged. The application does not connect to a
payment processor, create a service catalog, print a tax invoice, or determine
legal eligibility. Customer sales/services/rentals never post a stock movement.
If an authorized product or ammunition issue is part of an operation, staff
must record that separately through the existing stock-movement workflow.

Migration 015 stores recipient-scoped notifications in MariaDB, with unread
counts and read state. It records new assignments, approaching due dates,
assignment completion, significant stock-count variances, stock reaching its
reorder level, new user accounts, and role or permission changes. All roles
have a shared notification center and unread-count button; email delivery is
not included.

Migration 016 adds an optional one-to-one `ammunition_details` record for
ammunition-specific attributes. The existing `stock_batches` table continues
to hold receipt-level lot numbers, dates, and supplier references. Product stock
and price for ammunition use individual units; receiving or releasing whole
packages converts the entered integer package count to individual units using
the configured `units_per_package`. Purchase-order quantities should therefore
be entered as individual units or packages; saved quantities are normalized to
individual units.

Migration 014 adds optional batch tracking to stock receipts and purchase-order
receiving. Batch-tracked stock records its batch number, manufacturing and
expiration dates, received and remaining quantities, and supplier reference.
Tracked batches are allocated by earliest expiration date (FEFO) on stock-out;
expired batches are not issued. Count adjustments reduce untracked stock first,
then reconcile tracked batches. Receipts without batch details continue to use
the existing untracked-stock behavior. The Stock Movements page lists remaining
batches and shows batch allocations in movement history.

Migration 012 creates purchase requests, line items, and status history. Admins
can create and approve requests, confirm receipt to update product stock and
stock-movement history atomically, or cancel pending/approved requests. It also
adds the `purchases.manage` permission for Admin and Super Admin accounts.

Migration 013 adds stock-count references and review history. A count whose
actual quantity differs from its expected quantity by more than 10% is held
for Admin or Super Admin approval; its adjustment is posted only after approval.
Smaller variances continue to adjust stock immediately. Assignment, completion,
approval, and adjustment details are available in the stock-count history.

Migration 010 creates the `record_assignments` table (a product handed to a
Staff user as a stock count or review) and adds the permissions
`assignments.manage` (Admin and Super Admin), plus `staff.dashboard.view`,
`staff.assignments.view`, `staff.assignments.complete`, `staff.records.search`
and `staff.reports.view` (Staff). It also removes the company-wide
`dashboard.view`, `products.view`, `categories.view`, `suppliers.view`,
`inventory.view` and `inventory.manage` grants from Staff, so Staff work only
through their assignments.

Configure `INVENTORY_DB_*` database environment variables, then run
`build\Release\provision_admin.exe` once to create the initial Super Admin.
The tool prompts for the password without echoing it;
passwords are stored as PBKDF2-HMAC-SHA256 hashes using Windows CNG, never as
plain text. The first-admin operation is transactional and refuses to create
another account after any user exists.
For an installed copy, the tool is at `{app}\tools\provision_admin.exe`.

Sessions are held only in application memory, expire after 30 minutes idle or
8 hours maximum, and are invalidated when the application exits. The frontend
keeps only the opaque session token for its WebView tab; it is not a persistent
login across application restarts. Native actions enforce permissions loaded
from the database. Migration 004 creates `super_admin`, `admin`, and `staff`,
with granular product, category, supplier, inventory, user, role, and system
permissions. Existing `administrator` and `operator` assignments are migrated
to `super_admin` and `staff`. Staff can view records and record stock movements
by default; product and administrative changes can be granted by adding the
corresponding rows to `role_permissions`. Permission changes and account
deactivation are checked against the database on each protected action, so
they take effect for active sessions.

Migration 008 aligns existing grants with the implemented role boundaries:
Super Admin has full system access; Admin can manage business records and Staff
accounts, view the latest 100 audit records, and change general settings; Staff
can view inventory records and record stock movements but cannot manage
products, categories, suppliers, or settings. Staff can read the non-sensitive
company display name for application branding but cannot open or change
settings. Only Super Admin can manage
roles, backups, or system health. After applying it, sign out and back in (or
restart the app) to refresh the navigation permissions in the current session.
Native action authorization always checks the current database grants.

All roles use the same login and native authentication/session service; the
backend role returned by the authenticated session selects the landing page.
The sidebar uses the authenticated role and current permissions to show only
implemented pages. The Super Admin starts on System Overview; Admin and Staff
start on their respective dashboards. Admin business records reuse the product
service and support category/supplier/status filters, detailed product and
stock-history views, and audited active/inactive status changes. Admin
inventory transactions can filter by date, type, product, reference, and recorded user ID;
customer and range transactions are recorded separately in Customer Management. The
Reports page is reused for Admin Print & Export, including CSV and printing.
Staff can access read-only product/category/
supplier screens, stock movements, inventory transactions, and My Account. Staff also get
a separate, assignment-scoped Records & Reports page (`staff.reports.view`); the
company-wide Reports page remains Admin/Super Admin only.

Administration > User Accounts lists accounts and adds, edits, activates and
deactivates them. `users.manage` allows viewing all accounts and managing Staff accounts;
`roles.manage` (Super Admin) is also required to manage Admin or Super Admin
accounts and to assign roles. Nobody can deactivate or change the role of their
own account, and the last active Super Admin cannot be removed. Usernames cannot
be changed. Role & Permissions allows Super Admin to update Admin/Staff grants;
Super Admin grants are fixed and critical permissions are guarded in the
backend. Access Review lists effective role grants, account status, and recent
login/logout events. My Account permits profile/email changes and password
updates; password changes require the current password and invalidate all
active sessions.

Migration 009 adds the optional account email field and grants profile/password
self-service permissions to the three roles. System Preferences stores the
date/time formats, default reporting period, theme, and page-size choices
in the per-Windows-user settings file. Database Settings exposes
read-only connection health and server diagnostics; it never exposes or edits
credentials. The Super Admin overview aggregates existing user, inventory,
database, backup, and audit data. The user/account list includes user ID,
username, name, email, role, created date, and status.

Migration 005 creates `audit_logs` and grants `audit.view` to Super Admin and
Admin. Successful sign-ins/sign-outs, product/category/supplier creation,
edits and deactivations, stock movements, and authenticated access denials are
logged with the server-resolved
user ID, action, entity ID, and a fixed description. Request payloads,
passwords, hashes, product details, stock notes, and references are not stored.
The protected `get_audit_logs` native action and Administration > Audit log
page return the latest 100 entries for Admin and up to 500 for Super Admin
(100 by default). A database error while
recording an event is returned with `actionCompleted: true`; because audit
insertion follows the business action, check the affected record before
retrying.

Administration > System administration provides a live database health check
(server version, selected database, table count, and check time), protected by
`system.health.view`. Migration 006 initially grants that permission and
`backup.manage` to Super Admin and Admin, and `backup.restore` to Super Admin;
migration 008 restricts all health and backup operations to Super Admin.
Configure `MARIADB_DUMP_EXE` and `MARIADB_CLIENT_EXE` with the full paths to
the MariaDB command-line utilities to enable logical backup and restore.
`INVENTORY_BACKUP_DIR` optionally overrides the default location,
`%LOCALAPPDATA%\Company Inventory System\Backups`. The newest ten backups are
retained. Restore requires typing `RESTORE <database-name>` and automatically
creates a pre-restore backup first. Temporary MariaDB option files are ACL
restricted to the current Windows user and SYSTEM, then overwritten and
removed. Backups are plain SQL and contain sensitive company data; secure the
backup folder and any copies. Backups and restores are logged in the audit
table. A failed restore can leave partially restored data; the error identifies
the pre-restore backup to recover from.

The current audit implementation covers successful login/logout, product,
category, supplier, and stock movement changes, backup and restore, general
settings changes, user account changes, and customer registration,
identification/membership updates, customer transaction changes and
payment/refund recording. Customer audit entries retain action, record ID,
actor and allowlisted status values, not identity or payment references.

The General settings page lets Super Admins and Admins change the company
display name (up to 100 characters). This preference is stored in the current
Windows user's `%LOCALAPPDATA%\Company Inventory System\settings.txt` and is
applied to the application title and sidebar. Database connection credentials
remain environment-configured and are not editable in the application.

Application diagnostics are written to
`%LOCALAPPDATA%\Company Inventory System\Logs\application.log`. The logger
records startup and native action/audit failures without request bodies,
passwords, or database credentials. Files rotate at 2 MB, retaining three
older log files. If the log directory cannot be written, the failure is sent
to the Windows debugger output.

Category deactivation requires `categories.is_active`. Fresh databases get the
column from the initial schema; apply
[`database/migrations/002_category_management.sql`](database/migrations/002_category_management.sql)
to an existing database created before category management was added. Category
management is available from the Inventory navigation and provides search,
editing, soft deactivation, and product counts.

Stock quantities and movements use whole units. Stock-in and stock-out record
positive requested amounts as signed movement deltas; an adjustment enters the
desired on-hand quantity and records the difference from the previous quantity.
The stock update and its history row are committed together in one database
transaction. Ammunition stock is counted in individual units. Ammunition
products have a separate linked details record for manufacturer, caliber,
product type, packaging unit and size, supplier reference, documentation
reference, storage location, and regulatory classification. Stock-in,
stock-out, and stock-count forms accept either individual units or whole
packages; package quantities are converted using checked integer arithmetic.
The stored quantity, reorder level, and unit price are per individual unit,
so no fractional or rounded stock values are introduced. Lot numbers and
receipt-specific supplier references use the existing stock-batch tracking
records; ammunition receipts require a lot number and are recorded as tracked
batches. Ammunition products must start with zero initial stock; use Stock
Movements or a purchase-order receipt to record opening stock against its lot.

### Reports

Reporting has two separate responsibilities with separate permissions:

| | Company-wide reports | Staff assignment-scoped reports |
|---|---|---|
| Audience | Super Admin, Admin | Staff |
| Permission | `reports.view` | `staff.reports.view` |
| Page | `frontend/pages/reports.html` | `frontend/pages/staff-reports.html` |
| Scope | All company inventory and movements | Only work and records assigned to the signed-in Staff user |
| Reports | Inventory, Low Stock, Stock IN, Stock OUT, Stock Movement, Supplier, Product, and the management reports below | Assigned work summary, Completed work summary, Permitted transaction history, Relevant inventory records |
| Filters | Date, product, category, supplier | Date range |
| Output | Paginated results, CSV export, print | Paginated results, CSV export, print |

Staff reports are produced by the assignment service, which enforces the
permission and the assignment scoping in the native host rather than in the
browser.

#### Company-wide reports (Admin and Super Admin)

The Reports page (requires the `reports.view` permission: Super Admin and Admin
by default) provides Inventory, Low Stock, Stock IN, Stock OUT, Stock Movement,
Supplier, and Product reports, plus these management reports:

| Report | Shows | Dates filter on |
|---|---|---|
| Stock valuation | Value of stock on hand, with totals | Product added |
| Out of stock | Active products with no stock | Product added |
| Inventory movement summary | Incoming, outgoing and adjustments by category | Movement |
| Product performance | Units issued and received per product | Movement |
| Supplier performance | Purchase order fulfilment and days to receive | Order created |
| Stock adjustment | Adjustment movements with value, with totals | Movement |
| Inventory discrepancy | Stock counts that differed from the expected quantity | Count completed |
| Monthly inventory comparison | Opening to closing stock per month (last 12 by default) | Whole months |
| Opening and closing stock | Opening, new products, incoming, outgoing, adjustments and closing per product | Period |

Reports can be filtered by date, product, category, and supplier. Movements are
matched to the product's current category and supplier (Supplier performance
uses the supplier on the order). All values use the product's current unit
price; price history is not stored. Opening and closing stock are worked back
from the current quantity through the movement history, so quantities edited
directly in the database would distort past figures. Results are paginated by
the database. CSV export is limited to 50,000 rows and printing to 2,000 rows;
totals are shown on screen and in print, not in the CSV.

### Inventory transactions

The Transactions page (`inventory.view`) lists the complete stock movement
history, paginated, with date, type, product and reference number filters and a
read-only record view. These are stock movements, not customer-facing sales or
range services. Authorized Admin and Super Admin users can record a separate
stock movement from the Stock Movements page (`inventory.manage`).

### Customers and range transactions

The Customers & Range Transactions page (`customers.manage`) registers customer
contact details, records identification-check outcomes and membership periods,
and shows each customer's SALE, SERVICE and RENTAL history. Transactions receive
a receipt number and record the responsible staff account. Payments, pending
settlements, refunds and payment references are separate entries, with
overpayment/refund checks and cancellation controls. No customer transaction
automatically changes product stock.

### Windows deployment

The Inno Setup definition is
[`deploy/CompanyInventory.iss`](deploy/CompanyInventory.iss). Build the
`InventoryPrototype` and `provision_admin` Release targets first, then open
that script in Inno Setup 6 and compile it, or run
`ISCC.exe deploy\CompanyInventory.iss` from the repository root. The installer packages the
application, WebView2 loader, MariaDB Connector/C++ runtime, frontend assets,
database migrations, and the administrator provisioning utility.

Install the Microsoft Edge WebView2 Runtime and configure the MariaDB server,
the Microsoft Visual C++ 2015–2022 Redistributable (x64), database
credentials, and MariaDB backup client executable paths separately;
the installer does not install or configure a database server or embed
credentials. Apply migrations 001 through 021 in order (a fresh install needs
all of them; an existing database needs every migration it is missing) and provision the initial administrator before
signing in. The setup script currently assumes the Release output is in
`build\Release`.

## Security

This is a closed-source, company-owned project intended for internal use.

Security considerations during development include:

- Secure handling of database credentials.
- Use of prepared statements for database operations.
- Validation of user inputs.
- Role-based access control (Super Admin, Admin, Staff / Operator) for application functionality.
- Audit logging, access review, and backup and recovery for system protection.
- Protection of sensitive company information.
- Proper handling of communication between JavaScript and the C++ backend.

<em>Company Inventory System — Internal Development Project.</em>
