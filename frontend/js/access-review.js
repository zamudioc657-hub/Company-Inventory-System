(function () {
    const $ = (id) => document.getElementById(id);
    let accounts = [];
    let events = [];
    let grants = new Map();

    function cell(row, value) {
        const element = document.createElement("td");
        element.textContent = value == null ? "" : String(value);
        row.appendChild(element);
    }

    function render() {
        const term = $("accessReviewSearch").value.trim().toLowerCase();
        const role = $("accessReviewRole").value;
        const status = $("accessReviewStatus").value;
        const from = $("accessReviewFrom").value;
        const to = $("accessReviewTo").value;
        const rows = $("accessReviewRows");
        rows.replaceChildren();
        for (const account of accounts.filter((item) =>
            (!role || item.role === role) &&
            (!status || (status === "active") === item.active) &&
            [item.username, item.fullName, item.role]
                .some((text) => text.toLowerCase().includes(term)))) {
            const row = document.createElement("tr");
            cell(row, account.fullName);
            cell(row, account.username);
            cell(row, account.role);
            cell(row, (grants.get(account.role) || []).join(", "));
            cell(row, account.active ? "Active" : "Inactive");
            cell(row, Fmt.dateTime(account.createdAt));
            rows.appendChild(row);
        }
        $("accessReviewTable").hidden = rows.childElementCount === 0;
        const eventRows = $("accessReviewEvents");
        eventRows.replaceChildren();
        for (const entry of events.filter((item) =>
            (item.action === "user.login" || item.action === "user.logout" ||
                item.action === "access.denied") &&
            (!from || item.createdAt.slice(0, 10) >= from) &&
            (!to || item.createdAt.slice(0, 10) <= to))) {
            const row = document.createElement("tr");
            cell(row, Fmt.dateTime(entry.createdAt));
            cell(row, entry.actorUsername || `User ${entry.actorUserId}`);
            cell(row, entry.action);
            eventRows.appendChild(row);
        }
    }

    async function load() {
        $("accessReviewError").hidden = true;
        $("accessReviewLoading").hidden = false;
        try {
            const [userResult, auditResult, permissionResult] = await Promise.all([
                InventoryBridge.send({ action: "users.list" }),
                InventoryBridge.send({
                    action: "get_audit_logs", data: { limit: 500 }
                }),
                InventoryBridge.send({ action: "roles.permissions.get" })
            ]);
            accounts = userResult.users;
            events = auditResult.entries;
            grants = new Map(permissionResult.roles.map((item) =>
                [item.role, item.permissions]));
            render();
        } catch (error) {
            $("accessReviewError").textContent = error.message;
            $("accessReviewError").hidden = false;
        } finally {
            $("accessReviewLoading").hidden = true;
        }
    }

    App.registerPage("access-review", {
        mount() {
            $("accessReviewRefresh").addEventListener("click", load);
            $("accessReviewSearch").addEventListener("input", render);
            $("accessReviewRole").addEventListener("change", render);
            $("accessReviewStatus").addEventListener("change", render);
            $("accessReviewFrom").addEventListener("change", render);
            $("accessReviewTo").addEventListener("change", render);
            load();
        },
        unmount() {
            $("accessReviewRefresh")?.removeEventListener("click", load);
            $("accessReviewSearch")?.removeEventListener("input", render);
            $("accessReviewRole")?.removeEventListener("change", render);
            $("accessReviewStatus")?.removeEventListener("change", render);
            $("accessReviewFrom")?.removeEventListener("change", render);
            $("accessReviewTo")?.removeEventListener("change", render);
        }
    });
})();
