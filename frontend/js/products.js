// Products page. Mounted into the shell by navigation.js.
function mountProductsPage(root) {
    const $ = (id) => root.querySelector("#" + id);

    const els = {
        add: $("addProductButton"),
        search: $("searchInput"),
        filterCategory: $("filterCategory"),
        filterSupplier: $("filterSupplier"),
        filterStatus: $("filterStatus"),
        error: $("errorBanner"),
        loading: $("loading"),
        empty: $("emptyState"),
        emptyText: $("emptyText"),
        table: $("productTable"),
        rows: $("productRows"),
        dialog: $("productDialog"),
        form: $("productForm"),
        title: $("dialogTitle"),
        formError: $("formError"),
        sku: $("fieldSku"),
        name: $("fieldName"),
        description: $("fieldDescription"),
        category: $("fieldCategory"),
        supplier: $("fieldSupplier"),
        isAmmunition: $("fieldIsAmmunition"),
        ammunitionFields: $("ammunitionFields"),
        manufacturer: $("fieldManufacturer"),
        caliber: $("fieldCaliber"),
        productType: $("fieldProductType"),
        packagingUnit: $("fieldPackagingUnit"),
        unitsPerPackage: $("fieldUnitsPerPackage"),
        ammunitionSupplierReference: $("fieldAmmunitionSupplierReference"),
        documentationReference: $("fieldDocumentationReference"),
        storageLocation: $("fieldStorageLocation"),
        regulatoryClassification: $("fieldRegulatoryClassification"),
        price: $("fieldPrice"),
        priceLabel: $("fieldPriceLabel"),
        quantity: $("fieldQuantity"),
        quantityField: $("quantityField"),
        reorder: $("fieldReorder"),
        cancel: $("cancelButton"),
        save: $("saveButton")
    };
    const recordsPage = location.hash === "#/business-records";
    root.querySelector(".page-header h2").textContent =
        recordsPage ? "Business records" : "Products";
    els.add.hidden = !App.hasPermission("products.create");

    let products = [];
    let editingId = null; // null = creating a new product
    let activeCategories = [];
    let activeSuppliers = [];
    let categoriesLoaded = false;
    let suppliersLoaded = false;
    let editingProduct = null;

    function show(el, visible) {
        el.hidden = !visible;
    }

    function showError(message) {
        els.error.textContent = message;
        show(els.error, Boolean(message));
    }

    // ----- list ---------------------------------------------------------

    async function loadProducts() {
        showError("");
        show(els.loading, true);
        show(els.table, false);
        show(els.empty, false);

        try {
            const result = await InventoryBridge.send({
                action: "get_products",
                data: { includeInactive: true }
            });
            products = result.products;
            fillRecordFilters();
        } catch (error) {
            products = [];
            showError("Could not load products: " + error.message);
        } finally {
            show(els.loading, false);
        }

        render();
    }

    function matchesSearch(product, term) {
        if (!term) return true;
        return [product.sku, product.name, product.categoryName,
            product.supplierName]
            .some((value) => (value || "").toLowerCase().includes(term));
    }

    function fillRecordFilters() {
        const fill = (select, values, label) => {
            const selected = select.value;
            select.replaceChildren(new Option(label, ""));
            for (const [id, name] of values) {
                select.appendChild(new Option(name, String(id)));
            }
            select.value = [...select.options].some((option) =>
                option.value === selected) ? selected : "";
        };
        const categories = new Map();
        const suppliers = new Map();
        for (const product of products) {
            if (product.categoryId != null)
                categories.set(product.categoryId, product.categoryName);
            if (product.supplierId != null)
                suppliers.set(product.supplierId, product.supplierName);
        }
        fill(els.filterCategory, [...categories], "All categories");
        fill(els.filterSupplier, [...suppliers], "All suppliers");
    }

    function cell(text, className) {
        const td = document.createElement("td");
        td.textContent = text;
        if (className) td.className = className;
        return td;
    }

    function button(label, className, onClick) {
        const b = document.createElement("button");
        b.type = "button";
        b.textContent = label;
        if (className) b.className = className;
        b.addEventListener("click", onClick);
        return b;
    }

    function render() {
        const term = els.search.value.trim().toLowerCase();
        const visible = products.filter((p) =>
            matchesSearch(p, term) &&
            (!els.filterCategory.value ||
                String(p.categoryId) === els.filterCategory.value) &&
            (!els.filterSupplier.value ||
                String(p.supplierId) === els.filterSupplier.value) &&
            (!els.filterStatus.value ||
                (els.filterStatus.value === "active") === p.active));

        els.rows.replaceChildren();

        if (visible.length === 0) {
            els.emptyText.textContent = products.length === 0
                ? "No products yet. Click \"Add Product\" to create one."
                : "No products match your search.";
            show(els.table, false);
            show(els.empty, !els.error.textContent || products.length > 0);
            return;
        }

        show(els.empty, false);
        show(els.table, true);

        for (const p of visible) {
            const tr = document.createElement("tr");
            if (!p.active) tr.className = "inactive";

            tr.append(
                cell(p.sku),
                cell(p.name),
                cell(p.categoryName || "-"),
                cell(p.supplierName || "-"),
                cell(p.unitPrice, "num"),
                cell(String(p.quantity), "num"),
                cell(String(p.reorderLevel), "num")
            );

            const status = document.createElement("td");
            const badge = document.createElement("span");
            badge.className = "badge";
            if (!p.active) {
                badge.classList.add("inactive");
                badge.textContent = "Inactive";
            } else if (p.quantity <= p.reorderLevel) {
                badge.classList.add("low");
                badge.textContent = "Low stock";
            } else {
                badge.textContent = "Active";
            }
            status.appendChild(badge);
            tr.appendChild(status);
            tr.append(cell(Fmt.dateTime(p.createdAt)), cell(Fmt.dateTime(p.updatedAt)));

            const actions = document.createElement("td");
            actions.className = "actions";
            actions.appendChild(button("View", "secondary", () => showRecordDetails(p)));
            if (App.hasPermission("products.edit")) {
                actions.appendChild(button("Edit", "secondary", () => openForm(p)));
            }
            if (p.active && App.hasPermission("products.deactivate")) {
                actions.appendChild(
                    button("Deactivate", "danger", () => deactivate(p)));
            } else if (!p.active && App.hasPermission("products.edit")) {
                actions.appendChild(
                    button("Activate", "secondary", () => activate(p)));
            }
            tr.appendChild(actions);

            els.rows.appendChild(tr);
        }

    }

    async function showRecordDetails(product) {
        const error = root.querySelector("#recordDetailsError");
        const dialog = root.querySelector("#recordDetailsDialog");
        const list = root.querySelector("#recordDetailsList");
        const rows = root.querySelector("#recordHistoryRows");
        error.hidden = true;
        list.replaceChildren();
        rows.replaceChildren();
        try {
        const [details, movements] = await Promise.all([
            InventoryBridge.send({
                action: "get_product", data: { id: product.id }
            }),
            InventoryBridge.send({
                action: "get_stock_movements",
                data: { productId: product.id }
            })
        ]);
        const detailFields = [
            ["Record ID", details.id],
            ["SKU / Barcode", details.sku],
            ["Product", details.name],
            ["Description", details.description],
            ["Category", details.categoryName || "-"],
            ["Supplier", details.supplierName || "-"],
            ["Current stock", details.quantity],
            ["Unit price", details.unitPrice],
            ["Reorder level", details.reorderLevel],
            ["Status", details.active ? "Active" : "Inactive"],
            ["Created", Fmt.dateTime(details.createdAt)],
            ["Last updated", Fmt.dateTime(details.updatedAt)]
        ];
        if (details.ammunition) {
            const ammunition = details.ammunition;
            detailFields.push(
                ["Manufacturer", ammunition.manufacturer],
                ["Caliber", ammunition.caliber],
                ["Product type", ammunition.productType],
                ["Packaging", `${ammunition.packagingUnit} (${ammunition.unitsPerPackage} units)`],
                ["Ammunition supplier reference", ammunition.supplierReference],
                ["Documentation reference", ammunition.documentationReference],
                ["Storage location", ammunition.storageLocation],
                ["Regulatory classification", ammunition.regulatoryClassification]
            );
        }
        for (const [label, value] of detailFields) {
            const term = document.createElement("dt");
            term.textContent = label;
            const description = document.createElement("dd");
            description.textContent = value == null ? "-" : String(value);
            list.append(term, description);
        }
        for (const movement of movements.movements) {
            const row = document.createElement("tr");
            for (const value of [
                Fmt.dateTime(movement.createdAt), movement.type, movement.quantityChange,
                movement.referenceNumber, movement.notes
            ]) {
                const cell = document.createElement("td");
                cell.textContent = value == null ? "" : String(value);
                row.appendChild(cell);
            }
            rows.appendChild(row);
        }
        if (movements.movements.length === 0) {
            const row = document.createElement("tr");
            const cell = document.createElement("td");
            cell.colSpan = 5;
            cell.textContent = "No stock history recorded.";
            row.appendChild(cell);
            rows.appendChild(row);
        }
        dialog.showModal();
        } catch (requestError) {
        error.textContent =
            "Could not load record details: " + requestError.message;
        error.hidden = false;
        dialog.showModal();
        }
    }

    // ----- deactivate ---------------------------------------------------

    async function deactivate(product) {
        if (!confirm(`Deactivate "${product.name}" (${product.sku})?\n` +
                     "It will be hidden from the list but its history is kept.")) {
            return;
        }

        try {
            await InventoryBridge.send({
                action: "deactivate_product",
                data: { id: product.id }
            });
            await loadProducts();
        } catch (error) {
            showError("Could not deactivate product: " + error.message);
        }
    }

    async function activate(product) {
        if (!confirm(`Reactivate "${product.name}" (${product.sku})?`))
            return;
        try {
            await InventoryBridge.send({
                action: "activate_product",
                data: { id: product.id }
            });
            await loadProducts();
        } catch (error) {
            showError("Could not activate product: " + error.message);
        }
    }

    // ----- create / edit form -------------------------------------------

    async function loadCategories() {
        try {
            const result = await InventoryBridge.send({ action: "get_categories" });
            activeCategories = result.categories;
            categoriesLoaded = true;
            if (els.dialog.open) refreshCategoryOptions(editingProduct);
        } catch (error) {
            // Categories are optional; the product list can still be used.
            console.warn("Could not load categories:", error.message);
        }
    }

    async function loadSuppliers() {
        try {
            const result = await InventoryBridge.send({
                action: "list_suppliers",
                data: { includeInactive: false }
            });
            activeSuppliers = result.suppliers;
            suppliersLoaded = true;
            if (els.dialog.open) refreshSupplierOptions(editingProduct);
        } catch (error) {
            console.warn("Could not load suppliers:", error.message);
        }
    }

    function refreshCategoryOptions(product) {
        els.category.replaceChildren();
        const noneOption = document.createElement("option");
        noneOption.value = "";
        noneOption.textContent = "(none)";
        els.category.appendChild(noneOption);

        for (const category of activeCategories) {
            const option = document.createElement("option");
            option.value = String(category.id);
            option.textContent = category.name;
            els.category.appendChild(option);
        }

        if (product && product.categoryId !== null &&
            !activeCategories.some((category) => category.id === product.categoryId)) {
            const option = document.createElement("option");
            option.value = String(product.categoryId);
            option.textContent = product.categoryName +
                (categoriesLoaded ? " (inactive)" : "");
            els.category.appendChild(option);
        }

        els.category.value = product && product.categoryId !== null
            ? String(product.categoryId) : "";
    }

    function refreshSupplierOptions(product) {
        els.supplier.replaceChildren();
        const noneOption = document.createElement("option");
        noneOption.value = "";
        noneOption.textContent = "(none)";
        els.supplier.appendChild(noneOption);

        for (const supplier of activeSuppliers) {
            const option = document.createElement("option");
            option.value = String(supplier.id);
            option.textContent = supplier.name;
            els.supplier.appendChild(option);
        }

        if (product && product.supplierId !== null &&
            !activeSuppliers.some((supplier) => supplier.id === product.supplierId)) {
            const option = document.createElement("option");
            option.value = String(product.supplierId);
            option.textContent = (product.supplierName || "Inactive supplier") +
                (suppliersLoaded ? " (inactive)" : "");
            els.supplier.appendChild(option);
        }

        els.supplier.value = product && product.supplierId !== null
            ? String(product.supplierId) : "";
    }

    function openForm(product) {
        editingId = product ? product.id : null;
        editingProduct = product;
        els.title.textContent = product ? "Edit Product" : "Add Product";
        show(els.formError, false);

        els.sku.value = product ? product.sku : "";
        els.name.value = product ? product.name : "";
        els.description.value = product ? product.description : "";
        refreshCategoryOptions(product);
        refreshSupplierOptions(product);
        const ammunition = product ? product.ammunition : null;
        els.isAmmunition.checked = Boolean(ammunition);
        els.manufacturer.value = ammunition ? ammunition.manufacturer : "";
        els.caliber.value = ammunition ? ammunition.caliber : "";
        els.productType.value = ammunition ? ammunition.productType : "";
        els.packagingUnit.value = ammunition ? ammunition.packagingUnit : "";
        els.unitsPerPackage.value = ammunition
            ? String(ammunition.unitsPerPackage) : "1";
        els.ammunitionSupplierReference.value =
            ammunition ? ammunition.supplierReference : "";
        els.documentationReference.value =
            ammunition ? ammunition.documentationReference : "";
        els.storageLocation.value = ammunition ? ammunition.storageLocation : "";
        els.regulatoryClassification.value =
            ammunition ? ammunition.regulatoryClassification : "";
        updateAmmunitionFields();
        els.price.value = product ? product.unitPrice : "";
        els.quantity.value = product ? String(product.quantity) : "0";
        els.reorder.value = product ? String(product.reorderLevel) : "0";

        els.dialog.showModal();
        els.sku.focus();
    }

    function updateAmmunitionFields() {
        show(els.ammunitionFields, els.isAmmunition.checked);
        show(els.quantityField,
            editingId === null && !els.isAmmunition.checked);
        const initialStockLabel =
            els.quantityField.querySelector("label");
        initialStockLabel.textContent = els.isAmmunition.checked
            ? "Initial stock (individual units)"
            : "Initial stock";
        els.priceLabel.textContent = els.isAmmunition.checked
            ? "Unit price per individual unit *"
            : "Unit price *";
    }

    // Quick checks for fast feedback. The native ProductService repeats and
    // enforces every rule, so these are not a security boundary.
    function readForm() {
        const sku = els.sku.value.trim();
        const name = els.name.value.trim();
        const price = els.price.value.trim();
        const quantity = els.quantity.value.trim();
        const reorder = els.reorder.value.trim();

        if (!sku) throw new Error("SKU is required.");
        if (!name) throw new Error("Name is required.");
        if (!/^\d+(\.\d{1,2})?$/.test(price)) {
            throw new Error("Unit price must be a number with at most two decimals.");
        }
        if (editingId === null && !/^\d+$/.test(quantity)) {
            throw new Error("Initial stock must be a whole number, 0 or more.");
        }
        if (!/^\d+$/.test(reorder)) {
            throw new Error("Reorder level must be a whole number, 0 or more.");
        }

        let ammunition = null;
        if (els.isAmmunition.checked) {
            const unitsPerPackage = els.unitsPerPackage.value.trim();
            if (!els.manufacturer.value.trim() ||
                !els.caliber.value.trim() ||
                !els.productType.value.trim() ||
                !els.packagingUnit.value.trim()) {
                throw new Error(
                    "Manufacturer, caliber, product type and packaging unit are required.");
            }
            if (!/^\d+$/.test(unitsPerPackage) ||
                !Number.isSafeInteger(Number(unitsPerPackage)) ||
                Number(unitsPerPackage) < 1 ||
                Number(unitsPerPackage) > 2147483647) {
                throw new Error(
                    "Units per package must be a positive whole number.");
            }
            ammunition = {
                manufacturer: els.manufacturer.value.trim(),
                caliber: els.caliber.value.trim(),
                productType: els.productType.value.trim(),
                packagingUnit: els.packagingUnit.value.trim(),
                unitsPerPackage: Number(unitsPerPackage),
                supplierReference: els.ammunitionSupplierReference.value.trim(),
                documentationReference: els.documentationReference.value.trim(),
                storageLocation: els.storageLocation.value.trim(),
                regulatoryClassification:
                    els.regulatoryClassification.value.trim()
            };
        }

        const data = {
            sku,
            name,
            description: els.description.value.trim(),
            categoryId: els.category.value ? Number(els.category.value) : null,
            supplierId: els.supplier.value ? Number(els.supplier.value) : null,
            ammunition,
            unitPrice: price, // sent as text so it is never a float
            reorderLevel: Number(reorder)
        };
        if (editingId === null) {
            data.quantity = Number(quantity);
        } else {
            data.id = editingId;
            data.revision = editingProduct.revision;
        }
        return data;
    }

    async function submitForm(event) {
        event.preventDefault();
        show(els.formError, false);

        let data;
        try {
            data = readForm();
        } catch (error) {
            els.formError.textContent = error.message;
            show(els.formError, true);
            return;
        }

        els.save.disabled = true;
        try {
            await InventoryBridge.send({
                action: editingId === null ? "create_product" : "update_product",
                data
            });
            els.dialog.close();
            await loadProducts(); // refresh the list
        } catch (error) {
            els.formError.textContent = error.message;
            show(els.formError, true);
            loadProducts(); // so reopening the form shows the latest values
        } finally {
            els.save.disabled = false;
        }
    }

    // ----- wiring -------------------------------------------------------

    els.add.addEventListener("click", () => openForm(null));
    els.isAmmunition.addEventListener("change", updateAmmunitionFields);
    els.cancel.addEventListener("click", () => els.dialog.close());
    els.form.addEventListener("submit", submitForm);
    els.search.addEventListener("input", render);
    els.filterCategory.addEventListener("change", render);
    els.filterSupplier.addEventListener("change", render);
    els.filterStatus.addEventListener("change", render);
    root.querySelector("#closeRecordDetails").addEventListener(
        "click", () => root.querySelector("#recordDetailsDialog").close());

    loadCategories();
    loadSuppliers();
    loadProducts();
}

const productPage = { mount: mountProductsPage };
App.registerPage("products", productPage);
App.registerPage("business-records", productPage);
