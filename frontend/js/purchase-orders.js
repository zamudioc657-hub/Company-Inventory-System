function mountPurchaseOrdersPage(root) {
    const $ = (id) => root.querySelector("#" + id);
    const els = {
        error: $("purchaseOrdersError"),
        newOrder: $("newPurchaseOrderButton"),
        lowStockEmpty: $("lowStockEmpty"),
        lowStockTable: $("lowStockTable"),
        lowStockRows: $("lowStockRows"),
        loading: $("purchaseOrdersLoading"),
        empty: $("purchaseOrdersEmpty"),
        table: $("purchaseOrdersTable"),
        rows: $("purchaseOrdersRows"),
        refresh: $("refreshPurchaseOrdersButton"),
        dialog: $("purchaseOrderDialog"),
        form: $("purchaseOrderForm"),
        formError: $("purchaseOrderFormError"),
        supplier: $("purchaseOrderSupplier"),
        items: $("purchaseOrderItems"),
        addItem: $("addPurchaseOrderItemButton"),
        notes: $("purchaseOrderNotes"),
        cancel: $("cancelPurchaseOrderButton"),
        save: $("savePurchaseOrderButton"),
        details: $("purchaseOrderDetailsDialog"),
        detailsTitle: $("purchaseOrderDetailsTitle"),
        detailsError: $("purchaseOrderDetailsError"),
        detailsSummary: $("purchaseOrderDetailsSummary"),
        detailsItems: $("purchaseOrderDetailsItems"),
        history: $("purchaseOrderHistory"),
        closeDetails: $("closePurchaseOrderDetailsButton"),
        receiveDialog: $("receivePurchaseOrderDialog"),
        receiveForm: $("receivePurchaseOrderForm"),
        receiveTitle: $("receivePurchaseOrderTitle"),
        receiveError: $("receivePurchaseOrderError"),
        receiveItems: $("receivePurchaseOrderItems"),
        cancelReceive: $("cancelReceivePurchaseOrderButton"),
        confirmReceive: $("confirmReceivePurchaseOrderButton")
    };

    let products = [];
    let suppliers = [];
    let orderToReceive = null;

    function show(element, visible) {
        element.hidden = !visible;
    }

    function setError(message) {
        els.error.textContent = message;
        show(els.error, Boolean(message));
    }

    function cell(text, className) {
        const element = document.createElement("td");
        element.textContent = text == null ? "" : String(text);
        if (className) element.className = className;
        return element;
    }

    function button(label, className, onClick) {
        const element = document.createElement("button");
        element.type = "button";
        element.textContent = label;
        if (className) element.className = className;
        element.addEventListener("click", onClick);
        return element;
    }

    function renderLowStock() {
        const lowStock = products.filter((product) =>
            product.active && product.quantity <= product.reorderLevel);
        els.lowStockRows.replaceChildren();
        show(els.lowStockEmpty, lowStock.length === 0);
        show(els.lowStockTable, lowStock.length > 0);
        for (const product of lowStock) {
            const row = document.createElement("tr");
            row.append(
                cell(product.sku),
                cell(product.name),
                cell(product.supplierName || "Select when ordering"),
                cell(product.quantity, "num"),
                cell(product.reorderLevel, "num")
            );
            const statusCell = document.createElement("td");
            const badge = document.createElement("span");
            badge.className = "badge low";
            badge.textContent = product.quantity === 0 ? "Out of stock" : "Low stock";
            statusCell.appendChild(badge);
            row.appendChild(statusCell);
            const actions = document.createElement("td");
            actions.appendChild(button(
                "Create request", "secondary", () => openOrderForm(product)));
            row.appendChild(actions);
            els.lowStockRows.appendChild(row);
        }
    }

    function statusBadge(status) {
        const badge = document.createElement("span");
        badge.className = "badge";
        badge.textContent = status[0].toUpperCase() + status.slice(1);
        if (status === "pending") badge.classList.add("status-pending");
        else if (status === "approved") badge.classList.add("status-in-progress");
        else if (status === "cancelled") badge.classList.add("status-cancelled");
        return badge;
    }

    async function showDetails(order) {
        els.detailsError.textContent = "";
        show(els.detailsError, false);
        els.detailsTitle.textContent = "Purchase request #" + order.id;
        els.detailsItems.replaceChildren();
        els.history.replaceChildren();
        try {
            const details = await InventoryBridge.send({
                action: "get_purchase_order",
                data: { id: order.id }
            });
            els.detailsSummary.textContent =
                `${details.supplierName} · ${details.status} · ` +
                `Requested by ${details.createdByName} on ${Fmt.dateTime(details.createdAt)}` +
                (details.notes ? ` · ${details.notes}` : "");
            for (const item of details.items) {
                const row = document.createElement("tr");
                row.append(
                    cell(item.sku),
                    cell(item.productName),
                    cell(item.requestedQuantity, "num")
                );
                els.detailsItems.appendChild(row);
            }
            for (const change of details.history) {
                const row = document.createElement("tr");
                row.append(
                    cell(change.status),
                    cell(change.changedBy),
                    cell(Fmt.dateTime(change.changedAt)),
                    cell(change.note || "-")
                );
                els.history.appendChild(row);
            }
        } catch (error) {
            els.detailsError.textContent =
                "Could not load purchase request details: " + error.message;
            show(els.detailsError, true);
        }
        els.details.showModal();
    }

    async function updateOrder(order, action, confirmMessage) {
        if (confirmMessage && !confirm(confirmMessage)) return;
        setError("");
        try {
            await InventoryBridge.send({
                action,
                data: { id: order.id }
            });
            await loadOrders();
            if (action === "receive_purchase_order") await loadProducts();
        } catch (error) {
            setError("Could not update purchase request: " + error.message);
        }
    }

    function openReceiveOrder(order) {
        orderToReceive = order;
        els.receiveTitle.textContent = "Receive purchase request #" + order.id;
        els.receiveError.textContent = "";
        show(els.receiveError, false);
        els.receiveItems.replaceChildren();
        for (const item of order.items) {
            const section = document.createElement("section");
            section.className = "card";
            section.dataset.productId = String(item.productId);
            const product = products.find(
                (entry) => entry.id === item.productId);
            const ammunition = product ? product.ammunition : null;
            const heading = document.createElement("h3");
            heading.textContent =
                `${item.productName} (${item.sku}) · ${item.requestedQuantity} units`;
            const trackingLabel = document.createElement("label");
            const tracking = document.createElement("input");
            tracking.type = "checkbox";
            tracking.dataset.trackBatch = "true";
            tracking.checked = Boolean(ammunition);
            tracking.disabled = Boolean(ammunition);
            trackingLabel.append(
                tracking,
                ammunition ? " Record ammunition lot" : " Track this item by batch");

            const fields = document.createElement("div");
            fields.className = "field-row";
            fields.hidden = !tracking.checked;
            const addField = (labelText, fieldName, type, maxLength) => {
                const wrapper = document.createElement("div");
                wrapper.className = "field";
                const label = document.createElement("label");
                label.textContent = labelText;
                const input = document.createElement("input");
                input.type = type;
                input.dataset.batchField = fieldName;
                if (maxLength) input.maxLength = maxLength;
                label.appendChild(input);
                wrapper.appendChild(label);
                fields.appendChild(wrapper);
            };
            addField(
                ammunition ? "Lot / batch number *" : "Batch number *",
                "batchNumber", "text", 100);
            addField("Manufacturing date", "manufacturingDate", "date");
            addField("Expiration date", "expirationDate", "date");
            addField("Supplier reference", "supplierReference", "text", 100);
            tracking.addEventListener("change", () =>
                show(fields, tracking.checked));
            section.append(heading, trackingLabel, fields);
            els.receiveItems.appendChild(section);
        }
        els.receiveDialog.showModal();
    }

    async function submitReceiveOrder(event) {
        event.preventDefault();
        if (!orderToReceive) return;
        els.receiveError.textContent = "";
        show(els.receiveError, false);
        const batches = [];
        for (const section of els.receiveItems.children) {
            const tracking = section.querySelector("[data-track-batch]");
            if (!tracking.checked) continue;
            const value = (name) =>
                section.querySelector(`[data-batch-field="${name}"]`).value.trim();
            const batchNumber = value("batchNumber");
            if (!batchNumber) {
                els.receiveError.textContent = "Batch number is required for tracked items.";
                show(els.receiveError, true);
                return;
            }
            batches.push({
                productId: Number(section.dataset.productId),
                batchNumber,
                manufacturingDate: value("manufacturingDate"),
                expirationDate: value("expirationDate"),
                supplierReference: value("supplierReference")
            });
        }
        if (!confirm(
            `Confirm receipt of every item on purchase request #${orderToReceive.id}? Inventory will be updated.`))
            return;

        els.confirmReceive.disabled = true;
        try {
            await InventoryBridge.send({
                action: "receive_purchase_order",
                data: { id: orderToReceive.id, batches }
            });
            els.receiveDialog.close();
            orderToReceive = null;
            await Promise.all([loadOrders(), loadProducts()]);
        } catch (error) {
            els.receiveError.textContent =
                "Could not receive purchase request: " + error.message;
            show(els.receiveError, true);
        } finally {
            els.confirmReceive.disabled = false;
        }
    }

    function renderOrders(orders) {
        els.rows.replaceChildren();
        show(els.empty, orders.length === 0);
        show(els.table, orders.length > 0);
        for (const order of orders) {
            const row = document.createElement("tr");
            const summary = order.items.map((item) =>
                `${item.productName} × ${item.requestedQuantity}`).join(", ");
            row.append(
                cell("#" + order.id),
                cell(order.supplierName),
                cell(summary),
                document.createElement("td"),
                cell(order.createdByName),
                cell(Fmt.dateTime(order.createdAt))
            );
            row.children[3].appendChild(statusBadge(order.status));
            const actions = document.createElement("td");
            actions.className = "actions";
            actions.appendChild(button("Details", "secondary", () => showDetails(order)));
            if (order.status === "pending") {
                actions.appendChild(button("Approve", "secondary", () =>
                    updateOrder(order, "approve_purchase_order")));
            }
            if (order.status === "approved") {
                actions.appendChild(button("Receive goods", "", () =>
                    openReceiveOrder(order)));
            }
            if (order.status === "pending" || order.status === "approved") {
                actions.appendChild(button("Cancel", "danger", () =>
                    updateOrder(order, "cancel_purchase_order",
                        `Cancel purchase request #${order.id}?`)));
            }
            row.appendChild(actions);
            els.rows.appendChild(row);
        }
    }

    async function loadOrders() {
        show(els.loading, true);
        show(els.table, false);
        show(els.empty, false);
        try {
            const result = await InventoryBridge.send({
                action: "list_purchase_orders"
            });
            renderOrders(result.purchaseOrders);
        } catch (error) {
            setError("Could not load purchase requests: " + error.message);
        } finally {
            show(els.loading, false);
        }
    }

    async function loadProducts() {
        try {
            const result = await InventoryBridge.send({
                action: "get_products",
                data: { includeInactive: false }
            });
            products = result.products.filter((product) => product.active);
            renderLowStock();
        } catch (error) {
            products = [];
            renderLowStock();
            setError("Could not load products: " + error.message);
        }
    }

    async function loadSuppliers() {
        try {
            const result = await InventoryBridge.send({
                action: "list_suppliers",
                data: { includeInactive: false }
            });
            suppliers = result.suppliers;
        } catch (error) {
            suppliers = [];
            setError("Could not load suppliers: " + error.message);
        }
    }

    function refreshProductOptions(select, selectedId) {
        select.replaceChildren(new Option("Select a product", ""));
        for (const product of products) {
            const option = new Option(
                `${product.sku} · ${product.name} (stock: ${product.quantity})`,
                String(product.id));
            select.appendChild(option);
        }
        select.value = selectedId ? String(selectedId) : "";
    }

    function updateOrderQuantityUnits(productSelect, unitSelect) {
        const selectedUnit = unitSelect.value;
        const product = products.find(
            (item) => item.id === Number(productSelect.value));
        unitSelect.replaceChildren(new Option("Individual units", "units"));
        if (product && product.ammunition) {
            unitSelect.appendChild(new Option(
                `${product.ammunition.packagingUnit} (${product.ammunition.unitsPerPackage} units)`,
                "packages"));
        }
        unitSelect.value = [...unitSelect.options].some(
            (option) => option.value === selectedUnit)
            ? selectedUnit : "units";
    }

    function addItemRow(productId, quantity) {
        const row = document.createElement("div");
        row.className = "field-row purchase-order-item";
        const productField = document.createElement("div");
        productField.className = "field";
        const label = document.createElement("label");
        const productSelect = document.createElement("select");
        refreshProductOptions(productSelect, productId);
        label.append(document.createTextNode("Product"), productSelect);
        productField.appendChild(label);

        const quantityField = document.createElement("div");
        quantityField.className = "field";
        const quantityLabel = document.createElement("label");
        quantityLabel.textContent = "Quantity count";
        const quantityInput = document.createElement("input");
        quantityInput.type = "number";
        quantityInput.min = "1";
        quantityInput.step = "1";
        quantityInput.value = String(quantity || 1);
        quantityInput.dataset.orderQuantity = "true";
        quantityLabel.appendChild(quantityInput);
        quantityField.appendChild(quantityLabel);
        const unitField = document.createElement("div");
        unitField.className = "field";
        const unitLabel = document.createElement("label");
        unitLabel.textContent = "Count as";
        const unitSelect = document.createElement("select");
        unitSelect.dataset.orderQuantityUnit = "true";
        updateOrderQuantityUnits(productSelect, unitSelect);
        unitLabel.appendChild(unitSelect);
        unitField.appendChild(unitLabel);
        productSelect.addEventListener("change", () =>
            updateOrderQuantityUnits(productSelect, unitSelect));
        row.append(productField, quantityField, unitField,
            button("Remove", "danger", () => row.remove()));
        els.items.appendChild(row);
    }

    function openOrderForm(product) {
        els.formError.textContent = "";
        show(els.formError, false);
        els.notes.value = "";
        els.supplier.replaceChildren(new Option("Select a supplier", ""));
        for (const supplier of suppliers) {
            els.supplier.appendChild(new Option(supplier.name, String(supplier.id)));
        }
        const selectedSupplier = product && product.supplierId != null &&
            suppliers.some((supplier) => supplier.id === product.supplierId)
            ? String(product.supplierId) : "";
        els.supplier.value = selectedSupplier;
        els.items.replaceChildren();
        addItemRow(product ? product.id : null, product
            ? Math.max(product.reorderLevel - product.quantity, 1) : 1);
        els.dialog.showModal();
    }

    function readOrderForm() {
        if (!els.supplier.value)
            throw new Error("Select a supplier.");
        const rows = [...els.items.children];
        const items = rows.map((row) => {
            const productId = Number(row.querySelector("select").value);
            const requestedQuantity =
                Number(row.querySelector("[data-order-quantity]").value);
            const quantityUnit =
                row.querySelector("[data-order-quantity-unit]").value;
            if (!Number.isSafeInteger(productId) || productId <= 0)
                throw new Error("Choose a product for every request line.");
            if (!Number.isSafeInteger(requestedQuantity) || requestedQuantity <= 0 ||
                requestedQuantity > 2147483647)
                throw new Error("Requested quantities must be positive whole numbers.");
            return { productId, requestedQuantity, quantityUnit };
        });
        if (items.length === 0) throw new Error("Add at least one product.");
        if (new Set(items.map((item) => item.productId)).size !== items.length)
            throw new Error("A product can only appear once on a purchase request.");
        return {
            supplierId: Number(els.supplier.value),
            items,
            notes: els.notes.value.trim()
        };
    }

    async function submitOrder(event) {
        event.preventDefault();
        els.formError.textContent = "";
        show(els.formError, false);
        let data;
        try {
            data = readOrderForm();
        } catch (error) {
            els.formError.textContent = error.message;
            show(els.formError, true);
            return;
        }
        els.save.disabled = true;
        try {
            await InventoryBridge.send({
                action: "create_purchase_order",
                data
            });
            els.dialog.close();
            await loadOrders();
        } catch (error) {
            els.formError.textContent = "Could not create request: " + error.message;
            show(els.formError, true);
        } finally {
            els.save.disabled = false;
        }
    }

    els.newOrder.addEventListener("click", () => openOrderForm(null));
    els.addItem.addEventListener("click", () => addItemRow(null, 1));
    els.cancel.addEventListener("click", () => els.dialog.close());
    els.form.addEventListener("submit", submitOrder);
    els.refresh.addEventListener("click", loadOrders);
    els.closeDetails.addEventListener("click", () => els.details.close());
    els.cancelReceive.addEventListener("click", () =>
        els.receiveDialog.close());
    els.receiveForm.addEventListener("submit", submitReceiveOrder);

    Promise.all([loadProducts(), loadSuppliers(), loadOrders()]);
}

App.registerPage("purchase-orders", { mount: mountPurchaseOrdersPage });
