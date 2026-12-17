(function () {
    // [permission, label, plain-language description], grouped by area.
    const groups = [
        ["Dashboard", [
            ["dashboard.view", "View dashboard", "See the overview screen."]
        ]],
        ["Products", [
            ["products.view", "View products", "Browse the product list."],
            ["products.create", "Create products", "Add new products."],
            ["products.edit", "Edit products", "Change product details."],
            ["products.deactivate", "Deactivate products", "Retire products from use."]
        ]],
        ["Categories", [
            ["categories.view", "View categories", "Browse product categories."],
            ["categories.create", "Create categories", "Add new categories."],
            ["categories.edit", "Edit categories", "Change category details."],
            ["categories.deactivate", "Deactivate categories", "Retire categories from use."]
        ]],
        ["Suppliers", [
            ["suppliers.view", "View suppliers", "Browse the supplier list."],
            ["suppliers.create", "Create suppliers", "Add new suppliers."],
            ["suppliers.edit", "Edit suppliers", "Change supplier details."],
            ["suppliers.deactivate", "Deactivate suppliers", "Retire suppliers from use."]
        ]],
        ["Stock & reports", [
            ["inventory.view", "View transactions", "See stock transaction history."],
            ["inventory.manage", "Record stock movements", "Log stock coming in or going out."],
            ["reports.view", "Generate reports", "Create inventory reports."]
        ]],
        ["Firearm accountability", [
            ["firearms.manage", "Manage firearm registry", "Register individual firearms and maintain custody, status, inspection, maintenance, transfer, disposal, issuance, and return records, including issuance and return tracking."],
            ["firearms.clear_service", "Clear firearms for service", "Return an out-of-service firearm to service after maintenance and a passing inspection. Required before a withheld firearm can be issued again."]
        ]],
        ["Customer management", [
            ["customers.manage", "Manage customers and range transactions", "Register customers, record verification and membership, and maintain sales, service, rental, payment and refund history."]
        ]],
        ["Administration", [
            ["users.manage", "Manage Staff accounts", "Add and update Staff users."],
            ["audit.view", "View limited audit history", "See a record of recent activity."],
            ["system.config.view", "View general settings", "Read company-wide settings."],
            ["system.config.manage", "Manage general settings", "Change company-wide settings."]
        ]]
    ];
    // Mirrors the backend: Staff work through assignments, not company-wide
    // management, so these cannot be granted to the Staff role.
    const staffReserved = new Set([
        "products.create", "products.edit", "products.deactivate",
        "inventory.manage", "categories.create", "categories.edit",
        "categories.deactivate", "suppliers.create", "suppliers.edit",
        "suppliers.deactivate", "reports.view", "users.manage",
        "audit.view", "system.config.manage", "firearms.manage",
        "firearms.clear_service", "customers.manage"
    ]);
    const $ = (id) => document.getElementById(id);
    let roleData = [];
    let shownRole = "admin";
    let saved = "";
    let saving = false;

    function roleInput(role) {
        return $("permissionRole").querySelector(`input[value="${role}"]`);
    }

    // The backend keeps these on or off whatever is submitted.
    function lockFor(role, permission) {
        if (role === "staff" && staffReserved.has(permission)) {
            return { checked: false, note: "Not available to Staff" };
        }
        if (role === "staff" && permission === "system.config.view") {
            return { checked: true, note: "Always on" };
        }
        if (permission === "dashboard.view" ||
            (role === "admin" && permission === "users.manage")) {
            return { note: "Required" };
        }
        return null;
    }

    function boxes(root = $("rolePermissionList")) {
        return Array.from(root.querySelectorAll("input[name=permission]"));
    }

    function checkedValues() {
        return boxes().filter((box) => box.checked).map((box) => box.value);
    }

    function isDirty() {
        return checkedValues().join() !== saved;
    }

    // Refreshes counts, "select all" toggles and the save bar.
    function update(message) {
        const all = boxes();
        const on = all.filter((box) => box.checked).length;
        $("rolePermissionsSummary").textContent =
            `${on} of ${all.length} permissions turned on`;
        for (const card of $("rolePermissionList").children) {
            const toggle = card.querySelector(".permission-all");
            if (!toggle) continue;
            const editable = boxes(card).filter((box) => !box.disabled);
            toggle.textContent = editable.every((box) => box.checked)
                ? "Clear all" : "Select all";
        }
        const dirty = isDirty();
        $("rolePermissionsSave").disabled = saving || !dirty;
        $("rolePermissionsReset").disabled = saving || !dirty;
        $("rolePermissionsStatus").textContent =
            message || (dirty ? "You have unsaved changes." : "No changes to save.");
    }

    function element(tag, className, text) {
        const node = document.createElement(tag);
        if (className) node.className = className;
        if (text) node.textContent = text;
        return node;
    }

    function permissionRow(role, [permission, label, description]) {
        const lock = lockFor(role.role, permission);
        const row = element("label", "permission-row");
        const checkbox = element("input");
        checkbox.type = "checkbox";
        checkbox.name = "permission";
        checkbox.value = permission;
        checkbox.checked = lock?.checked ?? role.permissions.includes(permission);
        checkbox.disabled = Boolean(lock);

        const text = element("span", "permission-text");
        text.append(element("strong", "", label),
            element("span", "muted", description));
        row.append(checkbox, text);
        if (lock) row.append(element("span", "permission-note", lock.note));
        return row;
    }

    function render() {
        const role = roleData.find((item) => item.role === shownRole);
        const container = $("rolePermissionList");
        container.replaceChildren();
        if (!role) return;
        for (const [title, permissions] of groups) {
            const card = element("div", "card permission-card");
            const header = element("div", "permission-card-header");
            header.append(element("h3", "", title));
            card.append(header);
            for (const item of permissions) {
                card.append(permissionRow(role, item));
            }
            if (boxes(card).filter((box) => !box.disabled).length > 1) {
                const toggle = element("button", "secondary permission-all");
                toggle.type = "button";
                toggle.setAttribute("aria-description", title);
                toggle.addEventListener("click", () => {
                    const editable = boxes(card).filter((box) => !box.disabled);
                    const value = !editable.every((box) => box.checked);
                    for (const box of editable) box.checked = value;
                    update();
                });
                header.append(toggle);
            }
            container.appendChild(card);
        }
        saved = checkedValues().join();
        update();
    }

    function changeRole(event) {
        const next = event.target.value;
        if (roleData.length && isDirty() &&
            !window.confirm("Discard your unsaved changes?")) {
            roleInput(shownRole).checked = true;
            return;
        }
        shownRole = next;
        render();
    }

    function showError(message) {
        const banner = $("rolePermissionsError");
        banner.textContent = message;
        banner.hidden = false;
        banner.scrollIntoView({ block: "nearest" });
    }

    async function load() {
        $("rolePermissionsError").hidden = true;
        try {
            const result = await InventoryBridge.send({
                action: "get_role_permissions"
            });
            roleData = result.roles;
            render();
        } catch (error) {
            $("rolePermissionsSummary").textContent = "";
            showError(error.message);
        }
    }

    async function save(event) {
        event.preventDefault();
        $("rolePermissionsError").hidden = true;
        const role = shownRole;
        const permissions = checkedValues();
        saving = true;
        $("permissionRole").disabled = true;
        update("Saving...");
        let message = "";
        try {
            await InventoryBridge.send({
                action: "set_role_permissions",
                data: { role, permissions }
            });
            message = "Saved. Changes take effect on the next protected action.";
            await load();
            // Resync in case the edited role is the current user's own.
            App.refreshPermissions();
        } catch (error) {
            showError(error.message);
        } finally {
            saving = false;
            // The user may have left the page while the request was in flight.
            if ($("permissionRole")) {
                $("permissionRole").disabled = false;
                update(message);
            }
        }
    }

    function onToggle() {
        update();
    }

    App.registerPage("roles-permissions", {
        mount() {
            roleData = [];
            shownRole = "admin";
            saved = "";
            saving = false;
            roleInput(shownRole).checked = true;
            $("permissionRole").addEventListener("change", changeRole);
            $("rolePermissionList").addEventListener("change", onToggle);
            $("rolePermissionsReset").addEventListener("click", render);
            $("rolePermissionsForm").addEventListener("submit", save);
            load();
        },
        unmount() {
            $("permissionRole")?.removeEventListener("change", changeRole);
            $("rolePermissionList")?.removeEventListener("change", onToggle);
            $("rolePermissionsReset")?.removeEventListener("click", render);
            $("rolePermissionsForm")?.removeEventListener("submit", save);
        }
    });
})();
