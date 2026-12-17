function mountStockMovementsPage(root) {
    const $ = (id) => root.querySelector("#" + id);
    const els = {
        form: $("movementForm"),
        product: $("movementProduct"),
        type: $("movementType"),
        quantity: $("movementQuantity"),
        quantityUnit: $("movementQuantityUnit"),
        quantityUnitField: $("movementQuantityUnitField"),
        quantityLabel: $("movementQuantityLabel"),
        quantityHint: $("movementQuantityHint"),
        reference: $("movementReference"),
        notes: $("movementNotes"),
        trackBatch: $("trackMovementBatch"),
        batchFields: $("movementBatchFields"),
        batchNumber: $("movementBatchNumber"),
        batchNumberLabel: $("movementBatchNumberLabel"),
        manufacturingDate: $("movementManufacturingDate"),
        expirationDate: $("movementExpirationDate"),
        supplierReference: $("movementSupplierReference"),
        submit: $("submitMovementButton"),
        refresh: $("refreshMovementsButton"),
        historyProduct: $("historyProduct"),
        error: $("movementError"),
        loading: $("movementLoading"),
        empty: $("movementEmpty"),
        emptyText: $("movementEmptyText"),
        table: $("movementTable"),
        rows: $("movementRows"),
        batchLoading: $("batchLoading"),
        batchEmpty: $("batchEmpty"),
        batchTable: $("batchTable"),
        batchRows: $("batchRows"),
        customerIssueContext: $("customerIssueContext")
    };

    let products = [];
    let ammunitionBatchWasRequired = false;
    const customerReceipt =
        sessionStorage.getItem("customerStockIssueReference");
    if (customerReceipt) {
        sessionStorage.removeItem("customerStockIssueReference");
        els.type.value = "OUT";
        els.reference.value = customerReceipt;
        els.customerIssueContext.textContent =
            `Customer receipt ${customerReceipt} is linked as the reference. ` +
            "Confirm the product and quantity before recording this separate stock issue.";
        els.customerIssueContext.hidden = false;
    }

    function show(element, visible) {
        element.hidden = !visible;
    }

    function showError(message) {
        els.error.textContent = message;
        show(els.error, Boolean(message));
    }

    async function loadProducts() {
        try {
            const result = await InventoryBridge.send({
                action: "get_products",
                data: { includeInactive: false }
            });
            products = result.products;
            fillProductOptions();
            updateQuantityHint();
        } catch (error) {
            showError("Could not load products: " + error.message);
        }
    }

    function fillProductOptions() {
        for (const select of [els.product, els.historyProduct]) {
            const selected = select.value;
            select.replaceChildren();
            const defaultOption = document.createElement("option");
            defaultOption.value = "";
            defaultOption.textContent = select === els.product
                ? "Select a product" : "All products (recent 200)";
            select.appendChild(defaultOption);
            for (const product of products) {
                const option = document.createElement("option");
                option.value = String(product.id);
                option.textContent =
                    `${product.name} (${product.sku}) - ${product.quantity}` +
                    (product.ammunition ? " individual units" : " in stock");
                select.appendChild(option);
            }
            if ([...select.options].some((option) => option.value === selected)) {
                select.value = selected;
            }
        }
    }

    function updateQuantityHint() {
        const product = products.find(
            (item) => item.id === Number(els.product.value));
        const ammunition = product ? product.ammunition : null;
        show(els.quantityUnitField, Boolean(ammunition));
        if (ammunition) {
            els.quantityUnit.replaceChildren(
                new Option("Individual units", "units"),
                new Option(
                    `${ammunition.packagingUnit} (${ammunition.unitsPerPackage} units)`,
                    "packages"));
        } else {
            els.quantityUnit.value = "units";
        }
        const isStockIn = els.type.value === "IN";
        const requiresAmmunitionLot = Boolean(ammunition && isStockIn);
        if (requiresAmmunitionLot) {
            els.trackBatch.checked = true;
        } else if (ammunitionBatchWasRequired || !isStockIn) {
            els.trackBatch.checked = false;
        }
        els.trackBatch.disabled = !isStockIn || requiresAmmunitionLot;
        ammunitionBatchWasRequired = requiresAmmunitionLot;
        els.batchNumberLabel.textContent = ammunition
            ? "Lot / batch number *"
            : "Batch number *";
        show(els.batchFields, isStockIn && els.trackBatch.checked);
        if (els.type.value === "ADJUSTMENT") {
            els.quantityLabel.textContent = "New on-hand quantity *";
            els.quantityHint.textContent =
                ammunition
                    ? "Enter the total in the selected unit; package counts convert to individual units exactly."
                    : "Enter the counted stock total; this replaces the current on-hand count.";
        } else if (els.type.value === "OUT") {
            els.quantityLabel.textContent = "Quantity to release *";
            els.quantityHint.textContent =
                ammunition
                    ? "Choose individual units for partial packages, or enter whole packages. It cannot exceed current stock."
                    : "Enter the number of units to release. It cannot exceed current stock.";
        } else {
            els.quantityLabel.textContent = "Quantity received *";
            els.quantityHint.textContent =
                ammunition
                    ? "Enter individual units or whole packages; package quantities are converted to individual units exactly."
                    : "Enter the number of units received.";
        }
    }

    function cell(text, className) {
        const element = document.createElement("td");
        element.textContent = text;
        if (className) element.className = className;
        return element;
    }

    async function loadMovements() {
        showError("");
        show(els.loading, true);
        show(els.table, false);
        show(els.empty, false);
        try {
            const productId = els.historyProduct.value;
            const result = await InventoryBridge.send({
                action: "get_stock_movements",
                data: productId ? { productId: Number(productId) } : {}
            });
            render(result.movements);
        } catch (error) {
            showError("Could not load movement history: " + error.message);
            render([]);
        } finally {
            show(els.loading, false);
        }
    }

    function render(movements) {
        els.rows.replaceChildren();
        if (movements.length === 0) {
            els.emptyText.textContent = "No stock movements found.";
            show(els.table, false);
            show(els.empty, !els.error.textContent);
            return;
        }
        show(els.empty, false);
        show(els.table, true);
        for (const movement of movements) {
            const row = document.createElement("tr");
            const change = movement.quantityChange > 0
                ? `+${movement.quantityChange}`
                : String(movement.quantityChange);
            row.append(
                cell(Fmt.dateTime(movement.createdAt)),
                cell(`${movement.productName} (${movement.sku})`),
                cell(movement.type),
                cell(change, "num"),
                cell(movement.batchDetails || "-"),
                cell(movement.referenceNumber || "-"),
                cell(movement.notes || "-")
            );
            els.rows.appendChild(row);
        }
    }

    async function loadBatches() {
        show(els.batchLoading, true);
        show(els.batchTable, false);
        show(els.batchEmpty, false);
        try {
            const productId = els.historyProduct.value;
            const result = await InventoryBridge.send({
                action: "get_stock_batches",
                data: productId ? { productId: Number(productId) } : {}
            });
            renderBatches(result.batches);
        } catch (error) {
            showError("Could not load batch inventory: " + error.message);
            renderBatches([]);
        } finally {
            show(els.batchLoading, false);
        }
    }

    function renderBatches(batches) {
        els.batchRows.replaceChildren();
        if (batches.length === 0) {
            show(els.batchTable, false);
            show(els.batchEmpty, !els.error.textContent);
            return;
        }
        show(els.batchEmpty, false);
        show(els.batchTable, true);
        const now = new Date();
        const today = Date.UTC(
            now.getFullYear(), now.getMonth(), now.getDate());
        for (const batch of batches) {
            const row = document.createElement("tr");
            const statusCell = document.createElement("td");
            const badge = document.createElement("span");
            badge.className = "badge";
            if (batch.expirationDate) {
                const [year, month, day] = batch.expirationDate.split("-").map(Number);
                const expiry = Date.UTC(year, month - 1, day);
                const daysRemaining = Math.ceil(
                    (expiry - today) / (24 * 60 * 60 * 1000));
                if (daysRemaining < 0) {
                    badge.classList.add("low");
                    badge.textContent = "Expired";
                } else {
                    badge.textContent = daysRemaining === 0
                        ? "Expires today" : `Expires in ${daysRemaining} days`;
                }
            } else {
                badge.textContent = "No expiration date";
            }
            statusCell.appendChild(badge);
            row.append(
                cell(`${batch.productName} (${batch.sku})`),
                cell(batch.batchNumber),
                cell(Fmt.date(batch.manufacturingDate)),
                cell(Fmt.date(batch.expirationDate)),
                cell(batch.receivedQuantity, "num"),
                cell(batch.remainingQuantity, "num"),
                cell(batch.supplierReference || "-"),
                statusCell
            );
            els.batchRows.appendChild(row);
        }
    }

    async function submitMovement(event) {
        event.preventDefault();
        showError("");
        const productId = Number(els.product.value);
        const quantityText = els.quantity.value.trim();
        if (!productId) {
            showError("Select a product.");
            return;
        }
        if (!/^\d+$/.test(quantityText)) {
            showError("Quantity must be a non-negative whole number.");
            return;
        }
        const quantity = Number(quantityText);
        if (!Number.isSafeInteger(quantity) || quantity > 2147483647) {
            showError("Quantity is too large.");
            return;
        }
        if (els.type.value !== "ADJUSTMENT" && quantity === 0) {
            showError("Quantity must be greater than zero.");
            return;
        }
        if (els.trackBatch.checked && !els.batchNumber.value.trim()) {
            showError("Batch number is required for batch tracking.");
            return;
        }

        els.submit.disabled = true;
        try {
            await InventoryBridge.send({
                action: "record_stock_movement",
                data: {
                    productId,
                    type: els.type.value,
                    quantity,
                    quantityUnit: els.quantityUnit.value,
                    // The stock figure the user saw; the host rejects the
                    // count if it has changed since.
                    ...(els.type.value === "ADJUSTMENT" ? {
                        expectedQuantity: products.find(
                            (product) => product.id === productId).quantity
                    } : {}),
                    referenceNumber: els.reference.value.trim(),
                    notes: els.notes.value.trim(),
                    ...(els.trackBatch.checked ? {
                        batchNumber: els.batchNumber.value.trim(),
                        manufacturingDate: els.manufacturingDate.value,
                        expirationDate: els.expirationDate.value,
                        supplierReference: els.supplierReference.value.trim()
                    } : {})
                }
            });
            els.reference.value = "";
            els.customerIssueContext.hidden = true;
            els.notes.value = "";
            els.trackBatch.checked = false;
            els.batchNumber.value = "";
            els.manufacturingDate.value = "";
            els.expirationDate.value = "";
            els.supplierReference.value = "";
            updateQuantityHint();
            await Promise.all([loadProducts(), loadMovements(), loadBatches()]);
        } catch (error) {
            await loadProducts(); // show the latest stock figures
            showError("Could not record stock movement: " + error.message);
        } finally {
            els.submit.disabled = false;
        }
    }

    els.type.addEventListener("change", updateQuantityHint);
    els.product.addEventListener("change", updateQuantityHint);
    els.trackBatch.addEventListener("change", updateQuantityHint);
    els.form.addEventListener("submit", submitMovement);
    els.historyProduct.addEventListener("change", () =>
        Promise.all([loadMovements(), loadBatches()]));
    els.refresh.addEventListener("click", () =>
        Promise.all([loadProducts(), loadMovements(), loadBatches()]));

    updateQuantityHint();
    loadProducts();
    loadMovements();
    loadBatches();
}

App.registerPage("stock-movements", { mount: mountStockMovementsPage });
