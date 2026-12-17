(function () {
    const pending = new Map();
    let nextId = 1;
    const TIMEOUT_MS = 15000;

    function webview() {
        if (!window.chrome?.webview) {
            throw new Error("WebView2 bridge is unavailable.");
        }
        return window.chrome.webview;
    }

    // Responses from the native host: { id, ok, data | error }
    if (window.chrome?.webview) {
        window.chrome.webview.addEventListener("message", (event) => {
            const response = event.data;
            const entry = response && pending.get(response.id);
            if (!entry) return;

            pending.delete(response.id);
            clearTimeout(entry.timer);

            if (response.ok) {
                entry.resolve(response.data);
            } else {
                if (response.error === "Authentication required.") {
                    sessionStorage.removeItem("inventorySessionToken");
                    if (location.pathname !== "/pages/login.html") {
                        location.replace("/pages/login.html");
                    }
                }
                if (response.error === "You are not authorized to perform this action.") {
                    // Frontend permissions may be stale; let the app resync.
                    window.dispatchEvent(new Event("inventory:unauthorized"));
                }
                entry.reject(new Error(response.error || "Native error."));
            }
        });
    }

    window.InventoryBridge = {
        // Sends { action, data } to the native host; resolves with its reply.
        send(message) {
            const wv = webview();
            const id = String(nextId++);
            const data = { ...(message.data || {}) };
            const timeoutMs = Number.isFinite(message.timeoutMs) &&
                message.timeoutMs > TIMEOUT_MS
                ? Math.min(message.timeoutMs, 2 * 60 * 60 * 1000)
                : TIMEOUT_MS;
            const sessionToken = sessionStorage.getItem("inventorySessionToken");
            if (sessionToken && message.action !== "login") {
                data.sessionToken = sessionToken;
            }

            return new Promise((resolve, reject) => {
                const timer = setTimeout(() => {
                    pending.delete(id);
                    reject(new Error("The application did not respond. Please try again."));
                }, timeoutMs);

                pending.set(id, { resolve, reject, timer });

                wv.postMessage(JSON.stringify({
                    id,
                    action: message.action,
                    data
                }));
            });
        },

        // Same transport as send(), but never throws. Always resolves with
        // { success, data, message }; data is null on failure.
        async call(action, data, options) {
            try {
                const result = await InventoryBridge.send({
                    action, data, timeoutMs: options?.timeoutMs
                });
                return { success: true, data: result ?? null, message: "" };
            } catch (error) {
                return {
                    success: false,
                    data: null,
                    message: error?.message || "Something went wrong. Please try again."
                };
            }
        },

        // Loading -> backend response -> success or error. Callbacks run only
        // after the backend has answered, so a success message is never shown
        // before the database operation is confirmed.
        //   options: { loading(bool), onSuccess(data), onError(message),
        //              button (disabled while the request is in flight) }
        async run(action, data, options = {}) {
            if (options.button) options.button.disabled = true;
            options.loading?.(true);
            try {
                const response = await InventoryBridge.call(action, data, options);
                if (response.success) {
                    options.onSuccess?.(response.data);
                } else {
                    options.onError?.(response.message);
                }
                return response;
            } finally {
                options.loading?.(false);
                if (options.button) options.button.disabled = false;
            }
        }
    };
})();
