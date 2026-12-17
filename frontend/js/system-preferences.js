(function () {
    const $ = (id) => document.getElementById(id);
    async function load() {
        try {
            const data = await InventoryBridge.send({
                action: "get_system_settings"
            });
            $("prefDate").value = data.dateFormat;
            $("prefTime").value = data.timeFormat;
            $("prefPeriod").value = data.reportingPeriod;
            $("prefTheme").value = data.theme;
            $("prefPageSize").value = String(data.pageSize);
        } catch (error) {
            $("preferencesError").textContent = error.message;
            $("preferencesError").hidden = false;
        }
    }
    async function save(event) {
        event.preventDefault();
        $("preferencesError").hidden = true;
        $("preferencesStatus").hidden = true;
        $("preferencesSave").disabled = true;
        try {
            await InventoryBridge.send({
                action: "update_system_preferences",
                data: {
                    dateFormat: $("prefDate").value,
                    timeFormat: $("prefTime").value,
                    reportingPeriod: $("prefPeriod").value,
                    theme: $("prefTheme").value,
                    pageSize: Number($("prefPageSize").value)
                }
            });
            App.setSystemPreferences({ theme: $("prefTheme").value });
            $("preferencesStatus").textContent = "Preferences saved.";
            $("preferencesStatus").hidden = false;
        } catch (error) {
            $("preferencesError").textContent = error.message;
            $("preferencesError").hidden = false;
        } finally {
            $("preferencesSave").disabled = false;
        }
    }
    App.registerPage("system-preferences", {
        mount() {
            $("preferencesForm").addEventListener("submit", save);
            load();
        },
        unmount() {
            $("preferencesForm")?.removeEventListener("submit", save);
        }
    });
})();
