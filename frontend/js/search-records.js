// Search records: the product search, restricted by the native host to the
// records assigned to the signed-in Staff member.
(function () {
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const ui = window.StaffUI;
        const inputs = {
            name: $("searchName"),
            sku: $("searchSku"),
            categoryId: $("searchCategory"),
            status: $("searchStatus"),
            dateFrom: $("searchFrom"),
            dateTo: $("searchTo")
        };
        let mounted = true;
        let requestNumber = 0;
        cleanup = () => { mounted = false; };

        function showError(message) {
            $("searchError").textContent = message;
            $("searchError").hidden = !message;
        }

        async function showRecord(productId) {
            $("recordDialogError").hidden = true;
            $("recordDetails").replaceChildren();
            $("recordAssignments").replaceChildren();
            $("recordDialog").showModal();
            try {
                const r = await InventoryBridge.send({
                    action: "get_staff_record", data: { productId }
                });
                if (!mounted) return;

                const details = $("recordDetails");
                const pairs = [
                    ["Product", r.name], ["SKU", r.sku], ["Category", r.categoryName],
                    ["Supplier", r.supplierName], ["Description", r.description],
                    ["Current stock", `${r.quantity} ${r.unit}`],
                    ["Reorder level", r.reorderLevel],
                    ["Record status", r.active ? "Active" : "Inactive"]
                ];
                for (const [label, value] of pairs) {
                    details.append(ui.el("dt", label),
                        ui.el("dd", value === "" || value === null ? "-" : value));
                }

                $("recordAssignments").replaceChildren(...r.assignments.map((a) => {
                    const box = document.createElement("details");
                    const summary = ui.el("summary",
                        `#${a.id} · ${ui.typeLabel(a.type)} · ${ui.statusLabel(a.status)} · ${Fmt.date(a.assignedAt)}`);
                    const list = ui.el("dl", "", "supplier-details");
                    ui.fillAssignmentDetails(list, a);
                    box.append(summary, list);
                    if (ui.isOpen(a)) {
                        const go = ui.el("button", "Go to task", "secondary");
                        go.type = "button";
                        go.addEventListener("click", () => {
                            $("recordDialog").close();
                            ui.openTask(a.id);
                        });
                        box.appendChild(go);
                    }
                    return box;
                }));
            } catch (error) {
                if (!mounted) return;
                $("recordDialogError").textContent = error.message;
                $("recordDialogError").hidden = false;
            }
        }

        function render(records) {
            $("searchRows").replaceChildren(...records.map((r) => {
                const review = ui.el("button", "Review", "secondary");
                review.type = "button";
                review.addEventListener("click", () => showRecord(r.productId));
                const tr = ui.row([
                    r.sku, r.name, r.categoryName,
                    [`${r.quantity} ${r.unit}`, "num"],
                    [r.assignmentCount, "num"],
                    Fmt.dateTime(r.lastAssignedAt), review
                ]);
                tr.lastChild.className = "actions";
                return tr;
            }));
            $("searchTable").hidden = records.length === 0;
            $("searchEmpty").hidden = records.length > 0;
        }

        async function search() {
            const request = ++requestNumber;
            showError("");
            const data = {};
            for (const [key, input] of Object.entries(inputs)) {
                const value = input.value.trim();
                if (value) data[key] = key === "categoryId" ? Number(value) : value;
            }
            $("searchTable").hidden = true;
            $("searchEmpty").hidden = true;
            $("searchStatusLine").textContent = "Searching, one moment...";
            $("searchStatusLine").hidden = false;
            try {
                const result = await InventoryBridge.send({
                    action: "search_staff_records", data
                });
                if (!mounted || request !== requestNumber) return;
                render(result.records);
            } catch (error) {
                if (!mounted || request !== requestNumber) return;
                showError("Search failed: " + error.message);
            }
            if (mounted && request === requestNumber) $("searchStatusLine").hidden = true;
        }

        async function loadCategories() {
            try {
                const result = await InventoryBridge.send({
                    action: "get_staff_filter_options"
                });
                if (!mounted) return;
                for (const category of result.categories) {
                    const option = ui.el("option", category.name);
                    option.value = String(category.id);
                    inputs.categoryId.appendChild(option);
                }
            } catch (error) {
                if (mounted) showError("Could not load categories: " + error.message);
            }
        }

        $("searchForm").addEventListener("submit", (event) => {
            event.preventDefault();
            search();
        });
        $("searchClear").addEventListener("click", () => {
            for (const input of Object.values(inputs)) input.value = "";
            search();
        });
        $("recordClose").addEventListener("click", () => $("recordDialog").close());

        loadCategories();
        search();
    }

    App.registerPage("search-records", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
