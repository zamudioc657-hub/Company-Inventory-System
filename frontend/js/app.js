// Application bootstrap: verifies the native session before exposing pages.
// Wraps every table in a horizontally scrollable container, including tables
// that pages and dialogs add later, so wide tables are never clipped.
(function keepTablesScrollable() {
    function wrap(table) {
        const parent = table.parentElement;
        if (!parent || parent.classList.contains("table-scroll") ||
            parent.classList.contains("report-scroll")) return;
        const holder = document.createElement("div");
        holder.className = "table-scroll";
        parent.insertBefore(holder, table);
        holder.appendChild(table);
    }

    function wrapAll(root) {
        if (root.nodeType !== Node.ELEMENT_NODE) return;
        if (root.tagName === "TABLE") wrap(root);
        root.querySelectorAll("table").forEach(wrap);
    }

    new MutationObserver(mutations => {
        for (const mutation of mutations) {
            mutation.addedNodes.forEach(wrapAll);
        }
    }).observe(document.body, { childList: true, subtree: true });
    wrapAll(document.body);
})();

// Every modal gets an X button, and clicking the dimmed area outside a modal
// closes it. Works for dialogs that pages add later.
(function keepDialogsClosable() {
    function closeDialog(dialog) {
        if (typeof dialog.requestClose === "function") dialog.requestClose();
        else dialog.close();
    }

    function addCloseButton(dialog) {
        if (dialog.querySelector(":scope > .dialog-close")) return;
        const button = document.createElement("button");
        button.type = "button";
        button.className = "dialog-close";
        button.setAttribute("aria-label", "Close");
        button.title = "Close";
        button.textContent = "×";
        button.addEventListener("click", () => closeDialog(dialog));
        dialog.prepend(button);
    }

    function decorate(root) {
        if (root.nodeType !== Node.ELEMENT_NODE) return;
        if (root.tagName === "DIALOG") addCloseButton(root);
        root.querySelectorAll("dialog").forEach(addCloseButton);
    }

    new MutationObserver(mutations => {
        for (const mutation of mutations) mutation.addedNodes.forEach(decorate);
    }).observe(document.body, { childList: true, subtree: true });
    decorate(document.body);

    // A click counts as "outside" only when it both starts and ends on the
    // backdrop, so selecting text and releasing the mouse outside is safe.
    function onBackdrop(event) {
        const dialog = event.target;
        if (!(dialog instanceof HTMLDialogElement) || !dialog.open) return false;
        const box = dialog.getBoundingClientRect();
        return event.clientX < box.left || event.clientX > box.right ||
            event.clientY < box.top || event.clientY > box.bottom;
    }

    let pressedOnBackdrop = null;
    document.addEventListener("mousedown", event => {
        pressedOnBackdrop = onBackdrop(event) ? event.target : null;
    });
    document.addEventListener("click", event => {
        if (pressedOnBackdrop && pressedOnBackdrop === event.target &&
            onBackdrop(event)) {
            closeDialog(pressedOnBackdrop);
        }
        pressedOnBackdrop = null;
    });
})();

async function showAppInfo() {
    const footer = document.getElementById("sidebarFooter");
    try {
        const info = await InventoryBridge.send({ action: "get_app_info" });
        footer.textContent = `v${info.version} (${info.status})`;
    } catch (error) {
        footer.textContent = "Native host unavailable";
        footer.title = error.message;
    }
}

async function startAuthenticatedApp() {
    try {
        const session = await InventoryBridge.send({
            action: "get_current_session"
        });
        document.getElementById("userLabel").textContent =
            session.user.fullName + " (" + session.user.role + ")";
        App.setPermissions(session.user.permissions);
        App.setRole(session.user.role);
    } catch (error) {
        sessionStorage.removeItem("inventorySessionToken");
        location.replace("/pages/login.html");
        return;
    }

    document.getElementById("logoutButton").hidden = false;
    document.getElementById("notificationButton").hidden = false;
    document.getElementById("notificationButton").addEventListener("click", () => {
        App.navigateTo("notifications");
    });
    document.getElementById("logoutButton").addEventListener("click", async () => {
        const button = document.getElementById("logoutButton");
        button.disabled = true;
        try {
            await InventoryBridge.send({ action: "logout" });
        } finally {
            sessionStorage.removeItem("inventorySessionToken");
            location.replace("/pages/login.html");
        }
    });

    App.start();
    App.refreshNotificationCount();
    try {
        const settings = await InventoryBridge.send({
            action: "get_system_settings"
        });
        App.setCompanyName(settings.companyName);
        App.setSystemPreferences(settings);
    } catch (error) {
        console.error("Could not load general system settings.", error);
    }
    showAppInfo();
}

startAuthenticatedApp();
