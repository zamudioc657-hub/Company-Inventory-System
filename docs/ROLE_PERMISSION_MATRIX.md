# Role & Permission Matrix

This is the reference for reviewing any change to roles or permissions.

**The native backend is authoritative.** Every bridge action is authorized in
C++ (`AuthenticationService::requiredPermission` + `authorize`), and
permissions are re-read from the database on each request. Frontend route
visibility (`frontend/js/navigation.js`) and checkbox state
(`frontend/js/roles-permissions.js`) are usability aids only and must never be
relied on as a security control.

## Where role information lives

Role data is currently defined in four places. A permission change must update
**all** that apply, and this document.

| Concern | Location |
|---|---|
| Permission names + initial grants | `database/migrations/004`–`010_*.sql`, plus later migrations including `018_customer_transactions.sql` |
| Action → required permission (authoritative) | `src/application/AuthenticationService.cpp` `requiredPermission()` |
| Role-edit rules (reserved/fixed permissions, lockout guards) | `src/application/UserManagementService.cpp` (`assignablePermissions`, `kFixedStaffPermissions`, `updateRolePermissions`, `canManage`) |
| Role-specific logic outside permission checks | `src/desktop/AuditActions.cpp` (admin audit limit), `src/data/UserRepository.cpp` (last Super Admin guard) |
| Frontend menus / route guards (cosmetic) | `frontend/js/navigation.js` (`ROUTES`, `ROLE_NAVIGATION`) |
| Frontend role editor labels / staff-reserved list (cosmetic, mirrors backend) | `frontend/js/roles-permissions.js` |

## Roles

| Role | Purpose | Editable via Roles & permissions page? |
|---|---|---|
| `super_admin` | System owner: access control, backup, health, settings | No. Fixed to prevent lockout. |
| `admin` | Business records, users (Staff only), assignments, reports | Yes, within limits below |
| `staff` | Works only through assigned records | Mostly fixed: the `staff.*`, settings-view and own-account grants are always re-applied; the Reserved permissions cannot be granted |

## Matrix (default end state after migrations 004–020)

Yes = granted by default. "Reserved" = backend refuses to grant it to that role
through `set_role_permissions`.

| Permission | Purpose | Super Admin | Admin | Staff | Backend actions | Frontend pages |
|---|---|:-:|:-:|:-:|---|---|
| `dashboard.view` | Company dashboard | Yes | Yes | No | `get_dashboard` | dashboard, system-overview |
| `products.view` | Read products | Yes | Yes | No | `get_products`, `get_product` | business-records |
| `products.create` | Create products | Yes | Yes | Reserved | `create_product` | business-records |
| `products.edit` | Edit/activate products | Yes | Yes | Reserved | `update_product`, `activate_product` | business-records |
| `products.deactivate` | Deactivate products | Yes | Yes | Reserved | `deactivate_product` | business-records |
| `categories.view` | Read categories | Yes | Yes | No | `get_categories`, `list_categories` | categories |
| `categories.create` | Create categories | Yes | Yes | Reserved | `create_category` | categories |
| `categories.edit` | Edit categories | Yes | Yes | Reserved | `update_category` | categories |
| `categories.deactivate` | Deactivate categories | Yes | Yes | Reserved | `deactivate_category` | categories |
| `suppliers.view` | Read suppliers | Yes | Yes | No | `list_suppliers`, `get_supplier` | suppliers |
| `suppliers.create` | Create suppliers | Yes | Yes | Reserved | `create_supplier` | suppliers |
| `suppliers.edit` | Edit suppliers | Yes | Yes | Reserved | `update_supplier` | suppliers |
| `suppliers.deactivate` | Deactivate suppliers | Yes | Yes | Reserved | `deactivate_supplier` | suppliers |
| `inventory.view` | Read stock movements / transactions | Yes | Yes | No | `get_stock_movements`, `get_transactions` | transactions, stock-movements |
| `inventory.manage` | Record stock movements | Yes | Yes | Reserved | `record_stock_movement` | stock-movements |
| `firearms.manage` | Register and maintain individually tracked firearms, custody and lifecycle history, including issuing firearms, recording firearm returns, and viewing issuance history | Yes | Yes | Reserved | `list_firearms`, `get_firearm`, `create_firearm`, `update_firearm`, `record_firearm_custody`, `record_firearm_status`, `record_firearm_inspection`, `record_firearm_maintenance`, `transfer_firearm`, `dispose_firearm`, `issue_firearm`, `return_firearm` | firearms |
| `firearms.clear_service` | Return an out-of-service firearm to service after maintenance and a passing inspection | Yes | Yes | Reserved | `clear_firearm_service` | firearms |
| `customers.manage` | Manage customer records, range sales/services/rentals and payments | Yes | Yes | Reserved | `search_customers`, `get_customer`, `create_customer`, `update_customer_verification`, `update_customer_membership`, `get_customer_transactions`, `create_customer_transaction`, `update_customer_transaction_status`, `get_customer_payments`, `update_customer_payment_status`, `record_customer_payment` | customers |
| `reports.view` | Company reports | Yes | Yes | Reserved | `get_report`, `get_report_options` | reports, print-export |
| `users.manage` | Manage accounts (Admin: Staff accounts only) | Yes | Yes (cannot be removed) | Reserved | `get_users`, `create_user`, `update_user`, `deactivate_user`, `activate_user` | users, user-accounts, access-review |
| `roles.manage` | Assign roles, edit role grants | Yes | Reserved | Reserved | `assign_user_role`, `get_role_permissions`, `set_role_permissions` | roles-permissions |
| `assignments.manage` | Create / cancel / list work assignments | Yes | Yes | No | `create_assignment`, `list_assignments`, `cancel_assignment` | assignments |
| `staff.dashboard.view` | Staff "My work" | No | No | Yes (fixed) | `get_staff_dashboard` | staff-dashboard |
| `staff.assignments.view` | View own assignments | No | No | Yes (fixed) | `list_my_assignments`, `get_my_assignment` | assigned-records |
| `staff.assignments.complete` | Start / complete own assignments | No | No | Yes (fixed) | `start_assignment`, `complete_assignment` | authorized-tasks |
| `staff.records.search` | Search assignment-scoped records | No | No | Yes (fixed) | `search_staff_records`, `get_staff_record`, `get_staff_filter_options` | search-records |
| `staff.reports.view` | Staff reports | No | No | Yes (fixed) | `get_staff_report` | staff-reports |
| `audit.view` | Audit log (Admin capped at 100 rows) | Yes | Yes | Reserved | `get_audit_logs` | audit-logs |
| `system.health.view` | Health + recent errors | Yes | Reserved | Reserved | `get_system_health`, `get_recent_application_errors` | system-health, database-settings |
| `backup.manage` | List / create backups | Yes | Reserved | Reserved | `list_backups`, `create_backup` | backup-recovery |
| `backup.restore` | Restore a backup | Yes | Reserved | Reserved | `restore_backup` | backup-recovery |
| `system.config.view` | Read general settings (also shows company name) | Yes | Yes | Yes (fixed) | `get_system_settings` | all pages (company name) |
| `system.config.manage` | Change settings / preferences | Yes | Yes | Reserved | `update_system_settings`, `update_system_preferences` | system-settings, system-preferences |
| `account.profile.manage` | Edit own name/email | Yes | Yes | Yes (fixed) | `update_my_profile` | my-account |
| `account.password.change` | Change own password | Yes | Yes | Yes (fixed) | `change_my_password` | my-account |

Legacy: `system.configure` and `system.configure.limited` (migration 004) are
not referenced by any backend action or page and are superseded by
`system.config.*`.

`get_app_info` requires no permission. Any action not mapped in
`requiredPermission()` resolves to `unmapped.action`, which nobody holds, so
unmapped actions are denied by default.

## Rules enforced beyond the permission check

- **Super Admin is fixed:** `set_role_permissions` rejects `super_admin`.
- **Admin cannot be granted** `roles.manage`, `system.health.view`,
  `backup.manage`, `backup.restore`; must keep `users.manage` and `dashboard.view`.
- **Staff cannot be granted** the Reserved permissions above; the fixed staff
  set (`kFixedStaffPermissions`) is always re-applied on save.
- **Firearm registry** access is restricted to Admin and Super Admin. The
  `firearms.manage` grant is rejected for Staff, and firearm events are
  retained as an append-only per-asset accountability history.
- **Out-of-service firearms** cannot be issued. A failed or needs-maintenance
  inspection, open maintenance, or a damaged / needs-inspection return sets
  the asset status to `OUT_OF_SERVICE`. Only a user holding
  `firearms.clear_service` can return it to `ACTIVE`, and only after
  maintenance is completed and a passing inspection is recorded. Granting
  `firearms.manage` alone does not allow clearance.
- **Issuance recipients are free-text names, not verified accounts:** a
  firearm issuance stores the recipient as a name only. It is not a reference
  to a `users` or `customers` record, and the backend does not check that the
  recipient exists, is active, or is authorized to receive a firearm. The only
  enforced authorization is the issuing user's `firearms.manage` permission
  and Admin/Super Admin role. Enforcing recipient authorization would require
  storing a verified account reference (for example a `users.id` or
  `customers.id` foreign key) instead of, or alongside, the name.
- **Customer records** are restricted to Admin and Super Admin, including a
  backend role check that blocks Staff even if a grant is forged. Customer
  transactions and payments do not write inventory stock movements.
- **Staff-account scope:** a holder of `users.manage` without `roles.manage`
  can only list assignable role `staff`, create `staff` accounts, and manage
  `staff` accounts (`canManage`).
- **Role changes** require `roles.manage`; no self role change; inactive
  accounts cannot be re-roled; the last Super Admin cannot be demoted.
- **Own account / deactivation:** users cannot deactivate themselves.
- **Audit limit:** `get_audit_logs` caps Admin at 100 entries; roles other
  than Admin/Super Admin are refused even with the grant.
- **Sessions** re-read grants from the database on each request, so changes
  apply to live sessions.

## Frontend-only restrictions (not security controls)

`navigation.js` additionally restricts some routes by `roles` (for example
`backup-recovery`, `system-health`, `access-review` to Super Admin;
`staff-*` routes to Staff). These only shape menus; the backend permission
checks above are what actually protect each action.
Note `database-settings` is gated by `system.health.view` only.

## Checklist for a permission or role change

1. Add/alter the permission in a **new** migration (never edit applied ones);
   state grants for every role and revoke where needed.
2. Map each new backend action in `AuthenticationService::requiredPermission()`.
3. Update `UserManagementService.cpp` (`assignablePermissions`, reserved lists,
   fixed staff set) if the permission is role-editable.
4. Update `navigation.js` routes/menus and `roles-permissions.js` labels.
5. Update this document, then confirm the backend denies the action for every
   role marked "No".
