// User management page. The checks here are for convenience only; the native
// service enforces every rule again.
function mountUsersPage(root) {
    const $ = (id) => root.querySelector("#" + id);
    const els = {
        add: $("addUserButton"),
        search: $("userSearch"),
        error: $("userError"),
        loading: $("userLoading"),
        empty: $("userEmpty"),
        table: $("userTable"),
        rows: $("userRows"),
        dialog: $("userDialog"),
        form: $("userForm"),
        title: $("userDialogTitle"),
        formError: $("userFormError"),
        username: $("userUsername"),
        fullName: $("userFullName"),
        email: $("userEmail"),
        role: $("userRole"),
        passwordFields: $("userPasswordFields"),
        password: $("userPassword"),
        confirmPassword: $("userConfirmPassword"),
        cancel: $("cancelUserButton"),
        save: $("saveUserButton")
    };
    const ROLE_LABELS = {
        super_admin: "Super Admin",
        admin: "Admin",
        staff: "Staff"
    };

    let users = [];
    let assignableRoles = [];
    let editing = null;

    const roleLabel = (role) => ROLE_LABELS[role] || role || "-";

    function showError(message) {
        els.error.textContent = message;
        els.error.hidden = !message;
    }

    function showFormError(message) {
        els.formError.textContent = message;
        els.formError.hidden = !message;
    }

    async function loadUsers() {
        showError("");
        els.loading.hidden = false;
        try {
            const result = await InventoryBridge.send({ action: "get_users" });
            users = result.users;
            assignableRoles = result.assignableRoles;
        } catch (error) {
            users = [];
            assignableRoles = [];
            showError("Could not load users: " + error.message);
        } finally {
            els.loading.hidden = true;
        }
        els.add.disabled = assignableRoles.length === 0;
        render();
    }

    function cell(text) {
        const element = document.createElement("td");
        element.textContent = text;
        return element;
    }

    function button(label, className, onClick) {
        const element = document.createElement("button");
        element.type = "button";
        element.textContent = label;
        element.className = className;
        element.addEventListener("click", onClick);
        return element;
    }

    function render() {
        const term = els.search.value.trim().toLowerCase();
        const visible = users.filter((user) =>
            [user.username, user.fullName, roleLabel(user.role)]
                .some((value) => value.toLowerCase().includes(term)));
        els.rows.replaceChildren();
        els.table.hidden = visible.length === 0;
        els.empty.hidden = visible.length > 0 || Boolean(els.error.textContent);

        for (const user of visible) {
            const row = document.createElement("tr");
            if (!user.active) row.className = "inactive";
            row.append(
                cell(String(user.id)),
                cell(user.username),
                cell(user.fullName),
                cell(user.email || ""),
                cell(roleLabel(user.role)));
            // Created timestamps are included for account review.
            row.appendChild(cell(Fmt.dateTime(user.createdAt, "")));

            const badge = document.createElement("span");
            badge.className = user.active ? "badge" : "badge inactive";
            badge.textContent = user.active ? "Active" : "Inactive";
            const status = document.createElement("td");
            status.appendChild(badge);

            const actions = document.createElement("td");
            actions.className = "actions";
            if (user.canManage) {
                actions.appendChild(
                    button("Edit", "secondary", () => openForm(user)));
                if (user.active) {
                    actions.appendChild(
                        button("Deactivate", "danger", () => deactivate(user)));
                } else {
                    actions.appendChild(
                        button("Activate", "secondary", () => activate(user)));
                }
            }
            row.append(status, actions);
            els.rows.appendChild(row);
        }
    }

    function setRoleOptions(roles, selected) {
        els.role.replaceChildren(new Option("Select a role", ""));
        for (const role of roles) {
            els.role.add(new Option(roleLabel(role), role));
        }
        els.role.value = selected;
    }

    function clearPasswords() {
        els.password.value = "";
        els.confirmPassword.value = "";
    }

    function openForm(user) {
        editing = user;
        els.title.textContent = user ? "Edit User" : "Add User";
        showFormError("");
        clearPasswords();
        els.username.value = user ? user.username : "";
        els.username.disabled = Boolean(user);
        els.fullName.value = user ? user.fullName : "";
        els.email.value = user ? (user.email || "") : "";
        els.passwordFields.hidden = Boolean(user);

        const canAssign = App.hasPermission("roles.manage");
        const roles = user && !assignableRoles.includes(user.role)
            ? [...assignableRoles, user.role] : assignableRoles;
        setRoleOptions(roles, user ? user.role : "");
        els.role.disabled = Boolean(user) && (!canAssign || !user.active);

        els.dialog.showModal();
        (user ? els.fullName : els.username).focus();
    }

    function validate() {
        if (!editing && els.username.value.trim().length < 3) {
            return "Username must be at least 3 characters.";
        }
        if (!els.fullName.value.trim()) return "Full name is required.";
        if (els.email.value && !els.email.validity.valid)
            return "Enter a valid email address.";
        if (!els.role.value) return "Select a role.";
        if (!editing) {
            const length = els.password.value.length;
            if (length < 12 || length > 128) {
                return "Password must be 12 to 128 characters.";
            }
            if (els.password.value !== els.confirmPassword.value) {
                return "Passwords do not match.";
            }
        }
        return "";
    }

    async function save() {
        const fullName = els.fullName.value.trim();
        const role = els.role.value;
        if (!editing) {
            await InventoryBridge.send({
                action: "create_user",
                data: {
                    username: els.username.value.trim(),
                    fullName,
                    role,
                    email: els.email.value.trim(),
                    password: els.password.value
                }
            });
            return;
        }
        const email = els.email.value.trim();
        if (fullName !== editing.fullName || email !== (editing.email || "")) {
            await InventoryBridge.send({
                action: "update_user",
                data: { id: editing.id, fullName, email }
            });
        }
        if (role !== editing.role) {
            await InventoryBridge.send({
                action: "assign_user_role",
                data: { id: editing.id, role }
            });
        }
    }

    async function submitForm(event) {
        event.preventDefault();
        const problem = validate();
        showFormError(problem);
        if (problem) return;

        els.save.disabled = true;
        try {
            await save();
            clearPasswords();
            els.dialog.close();
            await loadUsers();
        } catch (error) {
            showFormError(error.message);
        } finally {
            els.save.disabled = false;
        }
    }

    async function deactivate(user) {
        if (!confirm(`Deactivate "${user.username}"? They will no longer be ` +
            "able to sign in.")) return;
        try {
            await InventoryBridge.send({
                action: "deactivate_user",
                data: { id: user.id }
            });
            await loadUsers();
        } catch (error) {
            showError("Could not deactivate user: " + error.message);
        }
    }

    async function activate(user) {
        try {
            await InventoryBridge.send({
                action: "activate_user",
                data: { id: user.id }
            });
            await loadUsers();
        } catch (error) {
            showError("Could not activate user: " + error.message);
        }
    }

    els.add.addEventListener("click", () => openForm(null));
    els.cancel.addEventListener("click", () => els.dialog.close());
    els.dialog.addEventListener("close", clearPasswords);
    els.form.addEventListener("submit", submitForm);
    els.search.addEventListener("input", render);
    loadUsers();
}

App.registerPage("users", { mount: mountUsersPage });
App.registerPage("user-accounts", { mount: mountUsersPage });
