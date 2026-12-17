(function () {
    const $ = (id) => document.getElementById(id);

    function showError(text) {
        const error = $("healthError");
        error.textContent = text;
        error.hidden = !text;
    }

    async function checkHealth() {
        $("healthLoading").hidden = false;
        $("healthDetails").hidden = true;
        showError("");
        try {
            const health = await InventoryBridge.send({
                action: "get_system_health"
            });
            $("healthStatus").textContent = "Connected";
            $("healthDatabase").textContent = health.databaseName;
            $("healthVersion").textContent = health.serverVersion;
            $("healthTableCount").textContent = String(health.tableCount);
            $("healthCheckedAt").textContent = health.checkedAt;
            $("healthDetails").hidden = false;
        } catch (error) {
            showError(error.message);
        } finally {
            $("healthLoading").hidden = true;
        }
    }

    App.registerPage("system-health", {
        mount() {
            $("healthRefresh").addEventListener("click", checkHealth);
            checkHealth();
        },
        unmount() {
            $("healthRefresh")?.removeEventListener("click", checkHealth);
        }
    });
})();
