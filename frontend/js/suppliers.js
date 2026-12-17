function mountSuppliersPage(root) {
    const $ = (id) => root.querySelector("#" + id);
    const els = {
        add: $("addSupplierButton"),
        search: $("supplierSearch"),
        includeInactive: $("includeInactiveSuppliers"),
        error: $("supplierError"),
        loading: $("supplierLoading"),
        empty: $("supplierEmpty"),
        emptyText: $("supplierEmptyText"),
        table: $("supplierTable"),
        rows: $("supplierRows"),
        dialog: $("supplierDialog"),
        form: $("supplierForm"),
        title: $("supplierDialogTitle"),
        formError: $("supplierFormError"),
        name: $("supplierName"),
        contact: $("supplierContact"),
        email: $("supplierEmail"),
        phone: $("supplierPhone"),
        address: $("supplierAddress"),
        cancel: $("cancelSupplierButton"),
        save: $("saveSupplierButton"),
        details: $("supplierDetailsDialog"),
        detailsTitle: $("supplierDetailsTitle"),
        detailsContact: $("supplierDetailsContact"),
        detailsEmail: $("supplierDetailsEmail"),
        detailsPhone: $("supplierDetailsPhone"),
        detailsAddress: $("supplierDetailsAddress"),
        detailsStatus: $("supplierDetailsStatus"),
        closeDetails: $("closeSupplierDetailsButton")
    };

    let suppliers = [];
    let editingId = null;

    function show(element, visible) {
        element.hidden = !visible;
    }

    function showError(message) {
        els.error.textContent = message;
        show(els.error, Boolean(message));
    }

    async function loadSuppliers() {
        showError("");
        show(els.loading, true);
        show(els.table, false);
        show(els.empty, false);
        try {
            const result = await InventoryBridge.send({
                action: "list_suppliers",
                data: { includeInactive: els.includeInactive.checked }
            });
            suppliers = result.suppliers;
        } catch (error) {
            suppliers = [];
            showError("Could not load suppliers: " + error.message);
        } finally {
            show(els.loading, false);
        }
        render();
    }

    function cell(text) {
        const element = document.createElement("td");
        element.textContent = text;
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

    function render() {
        const term = els.search.value.trim().toLowerCase();
        const visible = suppliers.filter((supplier) =>
            [supplier.name, supplier.contactName, supplier.email,
                supplier.phone, supplier.address]
                .some((value) => (value || "").toLowerCase().includes(term)));
        els.rows.replaceChildren();

        if (visible.length === 0) {
            els.emptyText.textContent = suppliers.length === 0
                ? "No suppliers yet. Click \"Add Supplier\" to create one."
                : "No suppliers match your search.";
            show(els.table, false);
            show(els.empty, !els.error.textContent || suppliers.length > 0);
            return;
        }

        show(els.empty, false);
        show(els.table, true);
        for (const supplier of visible) {
            const row = document.createElement("tr");
            if (!supplier.active) row.className = "inactive";
            row.append(
                cell(supplier.name),
                cell(supplier.contactName || "-"),
                cell(supplier.email || "-"),
                cell(supplier.phone || "-")
            );

            const statusCell = document.createElement("td");
            const badge = document.createElement("span");
            badge.className = "badge";
            if (supplier.active) {
                badge.textContent = "Active";
            } else {
                badge.classList.add("inactive");
                badge.textContent = "Inactive";
            }
            statusCell.appendChild(badge);
            row.appendChild(statusCell);

            const actions = document.createElement("td");
            actions.className = "actions";
            actions.append(
                button("Details", "secondary", () => showDetails(supplier)),
                button("Edit", "secondary", () => openForm(supplier))
            );
            if (supplier.active) {
                actions.appendChild(button(
                    "Deactivate", "danger", () => deactivate(supplier)));
            }
            row.appendChild(actions);
            els.rows.appendChild(row);
        }
    }

    function showDetails(supplier) {
        els.detailsTitle.textContent = supplier.name;
        els.detailsContact.textContent = supplier.contactName || "-";
        els.detailsEmail.textContent = supplier.email || "-";
        els.detailsPhone.textContent = supplier.phone || "-";
        els.detailsAddress.textContent = supplier.address || "-";
        els.detailsStatus.textContent = supplier.active ? "Active" : "Inactive";
        els.details.showModal();
    }

    function openForm(supplier) {
        editingId = supplier ? supplier.id : null;
        els.title.textContent = supplier ? "Edit Supplier" : "Add Supplier";
        els.formError.textContent = "";
        show(els.formError, false);
        els.name.value = supplier ? supplier.name : "";
        els.contact.value = supplier ? supplier.contactName : "";
        els.email.value = supplier ? supplier.email : "";
        els.phone.value = supplier ? supplier.phone : "";
        els.address.value = supplier ? supplier.address : "";
        els.dialog.showModal();
        els.name.focus();
    }

    async function submitForm(event) {
        event.preventDefault();
        els.formError.textContent = "";
        show(els.formError, false);
        const name = els.name.value.trim();
        if (!name) {
            els.formError.textContent = "Supplier name is required.";
            show(els.formError, true);
            return;
        }

        const data = {
            name,
            contactName: els.contact.value.trim(),
            email: els.email.value.trim(),
            phone: els.phone.value.trim(),
            address: els.address.value.trim()
        };
        if (editingId !== null) data.id = editingId;

        els.save.disabled = true;
        try {
            await InventoryBridge.send({
                action: editingId === null
                    ? "create_supplier" : "update_supplier",
                data
            });
            els.dialog.close();
            await loadSuppliers();
        } catch (error) {
            els.formError.textContent = error.message;
            show(els.formError, true);
        } finally {
            els.save.disabled = false;
        }
    }

    async function deactivate(supplier) {
        const message = `Deactivate "${supplier.name}"? Existing products will ` +
            "remain linked to this supplier, but it will no longer be selectable for new or edited products.";
        if (!confirm(message)) return;
        try {
            await InventoryBridge.send({
                action: "deactivate_supplier",
                data: { id: supplier.id }
            });
            await loadSuppliers();
        } catch (error) {
            showError("Could not deactivate supplier: " + error.message);
        }
    }

    els.add.addEventListener("click", () => openForm(null));
    els.cancel.addEventListener("click", () => els.dialog.close());
    els.closeDetails.addEventListener("click", () => els.details.close());
    els.form.addEventListener("submit", submitForm);
    els.search.addEventListener("input", render);
    els.includeInactive.addEventListener("change", loadSuppliers);
    loadSuppliers();
}

App.registerPage("suppliers", { mount: mountSuppliersPage });
