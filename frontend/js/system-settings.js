(function () {
    const $ = (id) => document.getElementById(id);

    async function loadSettings() {
        $("settingsError").hidden = true;
        try {
            const settings = await InventoryBridge.send({
                action: "get_system_settings"
            });
            $("companyName").value = settings.companyName;
        } catch (error) {
            $("settingsError").textContent = error.message;
            $("settingsError").hidden = false;
        }
    }

    async function saveSettings(event) {
        event.preventDefault();
        const button = $("settingsSave");
        button.disabled = true;
        $("settingsError").hidden = true;
        $("settingsStatus").hidden = true;
        try {
            const result = await InventoryBridge.send({
                action: "update_system_settings",
                data: { companyName: $("companyName").value }
            });
            $("companyName").value = result.companyName;
            App.setCompanyName(result.companyName);
            $("settingsStatus").textContent = "Settings saved.";
            $("settingsStatus").hidden = false;
        } catch (error) {
            $("settingsError").textContent = error.message;
            $("settingsError").hidden = false;
        } finally {
            button.disabled = false;
        }
    }

    App.registerPage("system-settings", {
        mount() {
            $("settingsForm").addEventListener("submit", saveSettings);
            loadSettings();
        },
        unmount() {
            $("settingsForm")?.removeEventListener("submit", saveSettings);
        }
    });
})();
