(function () {
    const $ = (id) => document.getElementById(id);

    function showBackupError(text) {
        const error = $("backupError");
        error.textContent = text;
        error.hidden = !text;
    }

    function formatBytes(bytes) {
        if (bytes < 1024) return `${bytes} B`;
        if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
        return `${(bytes / (1024 * 1024)).toFixed(1)} MB`;
    }

    async function loadBackups() {
        const table = $("backupTable");
        const empty = $("backupEmpty");
        showBackupError("");
        try {
            const result = await InventoryBridge.send({
                action: "list_backups"
            });
            const rows = $("backupRows");
            rows.replaceChildren();
            for (const backup of result.backups || []) {
                const row = document.createElement("tr");
                for (const text of [
                    Fmt.dateTime(backup.createdAt),
                    backup.fileName,
                    formatBytes(backup.sizeBytes)
                ]) {
                    const cell = document.createElement("td");
                    cell.textContent = text;
                    row.appendChild(cell);
                }
                const action = document.createElement("td");
                if (App.hasPermission("backup.restore")) {
                    const restore = document.createElement("button");
                    restore.type = "button";
                    restore.className = "secondary";
                    restore.dataset.backupFile = backup.fileName;
                    restore.textContent = "Restore";
                    action.appendChild(restore);
                }
                row.appendChild(action);
                rows.appendChild(row);
            }
            empty.hidden = rows.childElementCount > 0;
            table.hidden = rows.childElementCount === 0;
        } catch (error) {
            showBackupError(error.message);
            table.hidden = true;
            empty.hidden = true;
        }
    }

    async function createBackup() {
        const button = $("backupCreate");
        button.disabled = true;
        showBackupError("");
        $("backupStatus").hidden = false;
        $("backupStatus").textContent = "Creating your backup, please wait...";
        try {
            const result = await InventoryBridge.send({
                action: "create_backup",
                timeoutMs: 2 * 60 * 60 * 1000
            });
            $("backupStatus").textContent = `Backup created: ${result.fileName}`;
            await loadBackups();
        } catch (error) {
            $("backupStatus").hidden = true;
            showBackupError(error.message);
        } finally {
            button.disabled = false;
        }
    }

    async function restoreBackup(fileName) {
        let database = "";
        try {
            const health = await InventoryBridge.send({
                action: "get_system_health"
            });
            database = health.databaseName;
        } catch (error) {
            showBackupError("Could not determine the database: " + error.message);
            return;
        }
        if (!database) {
            showBackupError("Could not determine the database name.");
            return;
        }
        const confirmation = window.prompt(
            `This replaces database "${database}". A safety backup will be created first.\n\nType RESTORE ${database} to continue:`);
        if (confirmation === null) return;

        const status = $("backupStatus");
        status.hidden = false;
        status.textContent = "Saving a safety backup, then restoring. Please do not close the app...";
        showBackupError("");
        try {
            await InventoryBridge.send({
                action: "restore_backup",
                data: { fileName, confirmation },
                timeoutMs: 2 * 60 * 60 * 1000
            });
            status.textContent = `Restore completed from ${fileName}.`;
            await loadBackups();
        } catch (error) {
            status.hidden = true;
            showBackupError(error.message);
        }
    }

    function onBackupRowsClick(event) {
        const button = event.target.closest("button[data-backup-file]");
        if (button)
            restoreBackup(button.dataset.backupFile);
    }

    App.registerPage("backup-recovery", {
        mount() {
            $("backupCreate").addEventListener("click", createBackup);
            $("backupRefresh").addEventListener("click", loadBackups);
            $("backupRows").addEventListener("click", onBackupRowsClick);
            loadBackups();
        },
        unmount() {
            $("backupCreate")?.removeEventListener("click", createBackup);
            $("backupRefresh")?.removeEventListener("click", loadBackups);
            $("backupRows")?.removeEventListener("click", onBackupRowsClick);
        }
    });
})();
