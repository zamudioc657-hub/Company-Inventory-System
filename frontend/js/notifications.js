App.registerPage("notifications", {
    mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        let alive = true;
        this._stop = () => { alive = false; };

        async function load() {
            $("notificationsError").hidden = true;
            $("notificationsLoading").hidden = false;
            $("notificationsEmpty").hidden = true;
            $("notificationsList").hidden = true;
            try {
                const result = await InventoryBridge.send({
                    action: "get_notifications"
                });
                if (!alive) return;
                const list = $("notificationsList");
                list.replaceChildren(...result.notifications.map((item) => {
                    const row = document.createElement("li");
                    row.className = "notification-item" +
                        (item.readAt ? " notification-read" : " notification-unread");
                    const body = document.createElement("div");
                    const title = document.createElement("h3");
                    title.textContent = item.title;
                    const message = document.createElement("p");
                    message.textContent = item.message;
                    const meta = document.createElement("time");
                    meta.textContent = Fmt.dateTime(item.createdAt);
                    body.append(title, message, meta);
                    row.appendChild(body);
                    if (!item.readAt) {
                        const button = document.createElement("button");
                        button.type = "button";
                        button.className = "secondary";
                        button.textContent = "Mark as read";
                        button.addEventListener("click", async () => {
                            button.disabled = true;
                            try {
                                await InventoryBridge.send({
                                    action: "mark_notification_read",
                                    data: { id: item.id }
                                });
                                await load();
                                await App.refreshNotificationCount();
                            } catch (error) {
                                button.disabled = false;
                                $("notificationsError").textContent =
                                    "Could not update notification: " + error.message;
                                $("notificationsError").hidden = false;
                            }
                        });
                        row.appendChild(button);
                    }
                    return row;
                }));
                $("notificationsList").hidden = result.notifications.length === 0;
                $("notificationsEmpty").hidden = result.notifications.length > 0;
                await App.refreshNotificationCount();
            } catch (error) {
                if (!alive) return;
                $("notificationsError").textContent =
                    "Could not load notifications: " + error.message;
                $("notificationsError").hidden = false;
            } finally {
                if (alive) $("notificationsLoading").hidden = true;
            }
        }

        $("notificationsRefresh").addEventListener("click", load);
        $("notificationsMarkAll").addEventListener("click", async () => {
            $("notificationsMarkAll").disabled = true;
            try {
                await InventoryBridge.send({
                    action: "mark_all_notifications_read"
                });
                await load();
            } catch (error) {
                $("notificationsError").textContent =
                    "Could not mark notifications as read: " + error.message;
                $("notificationsError").hidden = false;
            } finally {
                $("notificationsMarkAll").disabled = false;
            }
        });
        load();
    },

    unmount() {
        if (this._stop) this._stop();
    }
});
