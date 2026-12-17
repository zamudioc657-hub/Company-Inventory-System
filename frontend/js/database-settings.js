(function () {
    const $ = (id) => document.getElementById(id);
    async function check() {
        $("databaseError").hidden = true;
        $("databaseDetails").hidden = true;
        $("databaseLoading").hidden = false;
        try {
            const [health, appInfo, errors] = await Promise.all([
                InventoryBridge.send({ action: "get_system_health" }),
                InventoryBridge.send({ action: "get_app_info" }),
                InventoryBridge.send({ action: "get_recent_application_errors" })
            ]);
            $("databaseName").textContent = health.databaseName;
            $("databaseVersion").textContent = health.serverVersion;
            $("databaseTables").textContent = String(health.tableCount);
            $("databaseChecked").textContent = Fmt.dateTime(health.checkedAt);
            $("applicationStatus").textContent =
                `Version ${appInfo.version}; uptime ${Math.floor(
                    appInfo.uptimeSeconds / 3600)}h ${Math.floor(
                    appInfo.uptimeSeconds % 3600 / 60)}m`;
            const errorList = $("databaseErrors");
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
            $("databaseDetails").hidden = false;
        } catch (error) {
            $("databaseError").textContent = error.message;
            $("databaseError").hidden = false;
        } finally {
            $("databaseLoading").hidden = true;
        }
    }
    App.registerPage("database-settings", {
        mount() {
            $("databaseCheck").addEventListener("click", check);
            check();
        },
        unmount() {
            $("databaseCheck")?.removeEventListener("click", check);
        }
    });
})();
