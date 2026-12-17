(function () {
    async function load() {
        const errorBox = document.getElementById("accountError");
        try {
            const result = await InventoryBridge.send({
                action: "get_current_session"
            });
            const user = result.user;
            document.getElementById("accountId").textContent = String(user.id);
            document.getElementById("accountUsername").textContent = user.username;
            document.getElementById("accountFullName").value = user.fullName;
            document.getElementById("accountEmail").value = user.email || "";
            document.getElementById("accountRole").textContent = user.role;
        } catch (error) {
            errorBox.textContent = error.message;
            errorBox.hidden = false;
        }
    }
    async function updateProfile(event) {
        event.preventDefault();
        const errorBox = document.getElementById("accountError");
        errorBox.hidden = true;
        try {
            const result = await InventoryBridge.send({
                action: "update_my_profile",
                data: {
                    fullName: document.getElementById("accountFullName").value,
                    email: document.getElementById("accountEmail").value
                }
            });
            document.getElementById("userLabel").textContent =
                `${result.user.fullName} (${result.user.role})`;
            document.getElementById("accountStatus").textContent =
                "Profile updated.";
            document.getElementById("accountStatus").hidden = false;
        } catch (error) {
            errorBox.textContent = error.message;
            errorBox.hidden = false;
        }
    }
    async function changePassword(event) {
        event.preventDefault();
        const errorBox = document.getElementById("accountError");
        const current = document.getElementById("currentPassword");
        const next = document.getElementById("newPassword");
        const confirm = document.getElementById("confirmNewPassword");
        errorBox.hidden = true;
        if (next.value !== confirm.value) {
            errorBox.textContent = "The new passwords do not match. Please try again.";
            errorBox.hidden = false;
            return;
        }
        try {
            await InventoryBridge.send({
                action: "change_my_password",
                data: {
                    currentPassword: current.value,
                    newPassword: next.value
                }
            });
            sessionStorage.removeItem("inventorySessionToken");
            location.replace("/pages/login.html");
        } catch (error) {
            errorBox.textContent = error.message;
            errorBox.hidden = false;
        } finally {
            current.value = "";
            next.value = "";
            confirm.value = "";
        }
    }
    App.registerPage("my-account", {
        mount() {
            load();
            document.getElementById("accountProfileForm")
                .addEventListener("submit", updateProfile);
            document.getElementById("passwordForm")
                .addEventListener("submit", changePassword);
        },
        unmount() {
            document.getElementById("accountProfileForm")
                ?.removeEventListener("submit", updateProfile);
            document.getElementById("passwordForm")
                ?.removeEventListener("submit", changePassword);
        }
    });
})();
