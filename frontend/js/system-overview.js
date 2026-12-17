(function () {
    const $ = (id) => document.getElementById(id);
    const cell = (row, value) => {
        const element = document.createElement("td");
        element.textContent = value == null ? "" : String(value);
        row.appendChild(element);
    };

    async function load() {
        $("overviewError").hidden = true;
        $("overviewContent").hidden = true;
        $("overviewLoading").hidden = false;
        try {
            const [users, inventory, health, audit, backups, appInfo, errors] = await Promise.all([
                InventoryBridge.send({ action: "get_users" }),
                InventoryBridge.send({ action: "get_dashboard" }),
                InventoryBridge.send({ action: "get_system_health" }),
                InventoryBridge.send({ action: "get_audit_logs", data: { limit: 10 } }),
                InventoryBridge.send({ action: "list_backups" }),
                InventoryBridge.send({ action: "get_app_info" }),
                InventoryBridge.send({ action: "get_recent_application_errors" })
            ]);
            $("userCount").textContent = String(users.users.length);
            $("activeUserCount").textContent =
                String(users.users.filter((user) => user.active).length);
            $("productCount").textContent = String(inventory.totalProducts);
            $("lowStockCount").textContent = String(inventory.lowStockProducts);
            $("healthSummary").textContent =
                `Connected to ${health.databaseName} (${health.serverVersion}); ` +
                `${health.tableCount} tables, checked ${Fmt.dateTime(health.checkedAt)}.`;
            $("appSummary").textContent =
                `Application ${appInfo.version}; uptime ${Math.floor(
                    appInfo.uptimeSeconds / 3600)}h ${Math.floor(
                    appInfo.uptimeSeconds % 3600 / 60)}m.`;
            const latestBackup = backups.backups[0];
            $("backupSummary").textContent = latestBackup
                ? `Latest backup: ${latestBackup.fileName} (${Fmt.dateTime(latestBackup.createdAt)})`
                : "No backups are currently available.";
            const errorList = $("overviewErrors");
            errorList.replaceChildren();
            for (const error of errors.errors) {
                const item = document.createElement("li");
                item.textContent = error;
                errorList.appendChild(item);
            }
            if (errorList.childElementCount === 0) {
                const item = document.createElement("li");
                item.textContent = "No recent application errors.";
                errorList.appendChild(item);
            }
            const movementRows = $("overviewMovementRows");
            movementRows.replaceChildren();
            for (const movement of inventory.recentMovements || []) {
                const row = document.createElement("tr");
                cell(row, Fmt.dateTime(movement.createdAt));
                cell(row, movement.productName);
                cell(row, movement.type);
                cell(row, movement.quantityChange);
                movementRows.appendChild(row);
            }
            const rows = $("overviewAuditRows");
            rows.replaceChildren();
            for (const entry of audit.entries) {
                const row = document.createElement("tr");
                cell(row, Fmt.dateTime(entry.createdAt));
                cell(row, entry.actorUsername || `User ${entry.actorUserId}`);
                cell(row, entry.action);
                cell(row, entry.previousValue);
                cell(row, entry.newValue);
                cell(row, entry.description);
                rows.appendChild(row);
            }
            $("overviewContent").hidden = false;
        } catch (error) {
            $("overviewError").textContent = error.message;
            $("overviewError").hidden = false;
        } finally {
            $("overviewLoading").hidden = true;
        }
    }

    App.registerPage("system-overview", {
        mount() {
            $("overviewRefresh").addEventListener("click", load);
            load();
        },
        unmount() {
            $("overviewRefresh")?.removeEventListener("click", load);
        }
    });
})();
