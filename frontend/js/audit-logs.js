(function () {
    const $ = (id) => document.getElementById(id);

    function showError(text) {
        const error = $("auditError");
        error.textContent = text;
        error.hidden = !text;
    }

    function addCell(row, value) {
        const cell = document.createElement("td");
        cell.textContent = value == null ? "" : String(value);
        row.appendChild(cell);
    }

    async function load() {
        const loading = $("auditLoading");
        const table = $("auditTable");
        const empty = $("auditEmpty");
        loading.hidden = false;
        table.hidden = true;
        empty.hidden = true;
        showError("");

        try {
            const result = await InventoryBridge.send({
                action: "get_audit_logs",
                data: { limit: 100 }
            });
            const rows = $("auditRows");
            rows.replaceChildren();
            for (const entry of result.entries || []) {
                const row = document.createElement("tr");
                addCell(row, Fmt.dateTime(entry.createdAt));
                addCell(row, entry.actorUsername || `User ${entry.actorUserId}`);
                addCell(row, entry.action);
                addCell(row, entry.entityType +
                    (entry.entityId ? ` #${entry.entityId}` : ""));
                addCell(row, entry.previousValue);
                addCell(row, entry.newValue);
                addCell(row, entry.description);
                rows.appendChild(row);
            }
            empty.hidden = rows.childElementCount > 0;
            table.hidden = rows.childElementCount === 0;
        } catch (error) {
            showError(error.message);
        } finally {
            loading.hidden = true;
        }
    }

    App.registerPage("audit-logs", {
        mount() {
            $("auditRefresh").addEventListener("click", load);
            load();
        },
        unmount() {
            $("auditRefresh")?.removeEventListener("click", load);
        }
    });
})();
