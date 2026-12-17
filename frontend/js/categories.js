function mountCategoriesPage(root) {
    const $ = (id) => root.querySelector("#" + id);
    const els = {
        add: $("addCategoryButton"),
        search: $("categorySearch"),
        includeInactive: $("includeInactive"),
        error: $("categoryError"),
        loading: $("categoryLoading"),
        empty: $("categoryEmpty"),
        emptyText: $("categoryEmptyText"),
        table: $("categoryTable"),
        rows: $("categoryRows"),
        dialog: $("categoryDialog"),
        form: $("categoryForm"),
        title: $("categoryDialogTitle"),
        formError: $("categoryFormError"),
        name: $("categoryName"),
        description: $("categoryDescription"),
        cancel: $("cancelCategoryButton"),
        save: $("saveCategoryButton")
    };

    let categories = [];
    let editingId = null;

    function show(element, visible) {
        element.hidden = !visible;
    }

    function showError(message) {
        els.error.textContent = message;
        show(els.error, Boolean(message));
    }

    async function loadCategories() {
        showError("");
        show(els.loading, true);
        show(els.table, false);
        show(els.empty, false);

        try {
            const result = await InventoryBridge.send({
                action: "list_categories",
                data: { includeInactive: els.includeInactive.checked }
            });
            categories = result.categories;
        } catch (error) {
            categories = [];
            showError("Could not load categories: " + error.message);
        } finally {
            show(els.loading, false);
        }

        render();
    }

    function cell(text, className) {
        const td = document.createElement("td");
        td.textContent = text;
        if (className) td.className = className;
        return td;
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
        const visible = categories.filter((category) =>
            [category.name, category.description]
                .some((value) => (value || "").toLowerCase().includes(term)));

        els.rows.replaceChildren();
        if (visible.length === 0) {
            els.emptyText.textContent = categories.length === 0
                ? "No categories yet. Click \"Add Category\" to create one."
                : "No categories match your search.";
            show(els.table, false);
            show(els.empty, !els.error.textContent || categories.length > 0);
            return;
        }

        show(els.empty, false);
        show(els.table, true);
        for (const category of visible) {
            const row = document.createElement("tr");
            if (!category.active) row.className = "inactive";
            row.append(
                cell(category.name),
                cell(category.description || "-"),
                cell(String(category.productCount), "num")
            );

            const statusCell = document.createElement("td");
            const badge = document.createElement("span");
            badge.className = "badge";
            if (category.active) {
                badge.textContent = "Active";
            } else {
                badge.classList.add("inactive");
                badge.textContent = "Inactive";
            }
            statusCell.appendChild(badge);
            row.appendChild(statusCell);

            const actions = document.createElement("td");
            actions.className = "actions";
            actions.appendChild(button(
                "Edit", "secondary", () => openForm(category)));
            if (category.active) {
                actions.appendChild(button(
                    "Deactivate", "danger", () => deactivate(category)));
            }
            row.appendChild(actions);
            els.rows.appendChild(row);
        }
    }

    function openForm(category) {
        editingId = category ? category.id : null;
        els.title.textContent = category ? "Edit Category" : "Add Category";
        els.formError.textContent = "";
        show(els.formError, false);
        els.name.value = category ? category.name : "";
        els.description.value = category ? category.description : "";
        els.dialog.showModal();
        els.name.focus();
    }

    async function submitForm(event) {
        event.preventDefault();
        els.formError.textContent = "";
        show(els.formError, false);

        const name = els.name.value.trim();
        if (!name) {
            els.formError.textContent = "Category name is required.";
            show(els.formError, true);
            return;
        }

        const data = {
            name,
            description: els.description.value.trim()
        };
        if (editingId !== null) data.id = editingId;

        els.save.disabled = true;
        try {
            await InventoryBridge.send({
                action: editingId === null
                    ? "create_category" : "update_category",
                data
            });
            els.dialog.close();
            await loadCategories();
        } catch (error) {
            els.formError.textContent = error.message;
            show(els.formError, true);
        } finally {
            els.save.disabled = false;
        }
    }

    async function deactivate(category) {
        const message = category.productCount > 0
            ? `Deactivate "${category.name}"? ${category.productCount} product(s) ` +
                "will remain assigned to it, but it will no longer be available for new products."
            : `Deactivate "${category.name}"? It can still be viewed when inactive categories are included.`;
        if (!confirm(message)) return;

        try {
            await InventoryBridge.send({
                action: "deactivate_category",
                data: { id: category.id }
            });
            await loadCategories();
        } catch (error) {
            showError("Could not deactivate category: " + error.message);
        }
    }

    els.add.addEventListener("click", () => openForm(null));
    els.cancel.addEventListener("click", () => els.dialog.close());
    els.form.addEventListener("submit", submitForm);
    els.search.addEventListener("input", render);
    els.includeInactive.addEventListener("change", loadCategories);

    loadCategories();
}

App.registerPage("categories", { mount: mountCategoriesPage });
