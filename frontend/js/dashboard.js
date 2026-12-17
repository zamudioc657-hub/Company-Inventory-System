// Dashboard page: every figure comes from the native host (MariaDB).
App.registerPage("dashboard", {
    mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        let alive = true;
        this._stop = () => { alive = false; };

        const error = $("dashError");
        const loading = $("dashLoading");
        const body = $("dashBody");

        function setText(id, value) {
            $(id).textContent = String(value);
        }

        function renderLowStock(items) {
            const rows = $("lowRows");
            rows.replaceChildren();
            $("lowEmpty").hidden = items.length > 0;
            $("lowTable").hidden = items.length === 0;

            for (const item of items) {
                const tr = document.createElement("tr");
                const cells = [
                    [item.sku, ""], [item.name, ""],
                    [String(item.quantity), "num"], [String(item.reorderLevel), "num"]
                ];
                for (const [text, cls] of cells) {
                    const td = document.createElement("td");
                    td.textContent = text;
                    if (cls) td.className = cls;
                    tr.appendChild(td);
                }
                rows.appendChild(tr);
            }
        }

        function renderTable(rowsId, tableId, emptyId, items, columns, emptyText) {
            const rows = $(rowsId);
            rows.replaceChildren();
            $(emptyId).textContent = emptyText;
            $(emptyId).hidden = items.length > 0;
            $(tableId).hidden = items.length === 0;

            for (const item of items) {
                const tr = document.createElement("tr");
                for (const [value, className] of columns(item)) {
                    const td = document.createElement("td");
                    td.textContent = String(value);
                    if (className) td.className = className;
                    tr.appendChild(td);
                }
                rows.appendChild(tr);
            }
        }

        function formatStockValue(value) {
            const [whole, fraction = "00"] = String(value).split(".");
            const grouped = whole.replace(/\B(?=(\d{3})+(?!\d))/g, ",");
            return grouped + "." + fraction.padEnd(2, "0").slice(0, 2);
        }

        function renderCriticalStock(items) {
            renderTable(
                "criticalRows", "criticalTable", "criticalEmpty", items,
                (item) => [
                    [item.sku, ""],
                    [item.name, ""],
                    [String(item.reorderLevel), "num"]
                ],
                "All active products have stock available.");
        }

        function renderRecentMovements(items) {
            renderTable(
                "movementRows", "movementTable", "movementEmpty", items,
                (item) => [
                    [`${item.productName} (${item.sku})`, ""],
                    [item.type, ""],
                    [item.quantityChange > 0
                        ? `+${item.quantityChange}` : item.quantityChange, "num"],
                    [Fmt.dateTime(item.createdAt), ""]
                ],
                "No stock movements recorded.");
        }

        function renderRecentlyAdded(items) {
            renderTable(
                "recentProductRows", "recentProductTable",
                "recentProductEmpty", items,
                (item) => [
                    [item.sku, ""],
                    [item.name, ""],
                    [String(item.quantity), "num"],
                    [Fmt.dateTime(item.createdAt), ""]
                ],
                "No products added yet.");
        }

        function renderActivity(items) {
            renderTable(
                "activityRows", "activityTable", "activityEmpty", items,
                (item) => [
                    [item.type, ""],
                    [String(item.count), "num"],
                    [String(item.units), "num"]
                ],
                "No stock activity recorded yet.");
        }

        async function load() {
            error.hidden = true;
            loading.hidden = false;
            body.hidden = true;

            try {
                const d = await InventoryBridge.send({ action: "get_dashboard" });
                if (!alive) return;

                setText("statTotal", d.totalProducts);
                setText("statActive", d.activeProducts);
                setText("statLow", d.lowStockProducts);
                setText("statSuppliers", d.totalSuppliers);
                setText("statStockValue", formatStockValue(d.totalStockValue));
                setText("statCritical", d.criticalStockProducts);
                renderLowStock(d.lowStock);
                renderCriticalStock(d.criticalStock);
                renderRecentMovements(d.recentMovements);
                renderRecentlyAdded(d.recentlyAddedProducts);
                renderActivity(d.movementSummaries);
                body.hidden = false;
            } catch (e) {
                if (!alive) return;
                error.textContent = "Could not load the dashboard: " + e.message;
                error.hidden = false;
            } finally {
                if (alive) loading.hidden = true;
            }
        }

        $("dashRefresh").addEventListener("click", load);
        load();
    },

    unmount() {
        if (this._stop) this._stop();
    }
});
