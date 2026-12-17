// Administrator page for creating and cancelling work assignments. The
// assigner is the signed-in administrator (taken from the session by the
// native host); assignments.manage is enforced there, not here.
(function () {
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const ui = window.StaffUI;
        let mounted = true;
        cleanup = () => { mounted = false; };

        function showError(message) {
            $("adminAssignError").textContent = message;
            $("adminAssignError").hidden = !message;
        }

        function showNotice(message) {
            $("adminAssignNotice").textContent = message;
            $("adminAssignNotice").hidden = !message;
        }

        async function cancel(a) {
            showError("");
            try {
                await InventoryBridge.send({ action: "cancel_assignment", data: { id: a.id } });
                if (!mounted) return;
                showNotice(`Assignment #${a.id} cancelled.`);
                await load();
            } catch (error) {
                if (mounted) showError(error.message);
            }
        }

        async function review(a, decision) {
            showError("");
            try {
                await InventoryBridge.send({
                    action: "review_stock_count",
                    data: {
                        id: a.id,
                        decision,
                        notes: $("adminAssignReviewNotes").value.trim()
                    }
                });
                if (!mounted) return;
                showNotice(`Stock count ${a.countReference} ${decision === "APPROVE" ? "approved" : "rejected"}.`);
                await load();
            } catch (error) {
                if (mounted) showError(error.message);
            }
        }

        function render(assignments) {
            $("adminAssignRows").replaceChildren(...assignments.map((a) => {
                const action = ui.el("span");
                if (ui.isOpen(a)) {
                    const cancelButton = ui.el("button", "Cancel", "secondary");
                    cancelButton.type = "button";
                    cancelButton.addEventListener("click", () => cancel(a));
                    action.appendChild(cancelButton);
                }
                if (a.approvalStatus === "PENDING") {
                    for (const [decision, label] of [["APPROVE", "Approve"], ["REJECT", "Reject"]]) {
                        const button = ui.el("button", label, decision === "APPROVE" ? "" : "secondary");
                        button.type = "button";
                        button.addEventListener("click", () => review(a, decision));
                        action.appendChild(button);
                    }
                }
                const movement = a.movementId
                    ? `${a.movementReference || "#" + a.movementId}: ${ui.signed(a.movementQuantityChange)} (${Fmt.dateTime(a.movementAt)})${a.movementNotes ? " - " + a.movementNotes : ""}`
                    : "-";
                const reviewHistory = a.approvedAt
                    ? `${a.approvedByName} (${Fmt.dateTime(a.approvedAt)})${a.approvalNotes ? ": " + a.approvalNotes : ""}`
                    : "-";
                const tr = ui.row([
                    a.countReference || `#${a.id}`, `${a.productName} (${a.sku})`, a.assignedToName,
                    ui.typeLabel(a.type), ui.badge(a.status),
                    Fmt.date(a.assignedAt), Fmt.dateTime(a.completedAt),
                    Fmt.date(a.dueDate),
                    [a.type === "STOCK_COUNT" ? a.expectedQuantity : "-", "num"],
                    [a.type === "STOCK_COUNT" ? a.actualQuantity : "-", "num"],
                    [a.type === "STOCK_COUNT" ? ui.signed(a.variance) : "-", "num"],
                    ui.approvalBadge(a.approvalStatus),
                    reviewHistory,
                    movement,
                    action
                ]);
                tr.lastChild.className = "actions";
                return tr;
            }));
            $("adminAssignTable").hidden = assignments.length === 0;
            $("adminAssignEmpty").hidden = assignments.length > 0;
        }

        async function load() {
            try {
                const data = {};
                if ($("adminAssignFilter").value) data.status = $("adminAssignFilter").value;
                if ($("adminAssignApprovalFilter").value) {
                    data.approvalStatus = $("adminAssignApprovalFilter").value;
                }
                const result = await InventoryBridge.send({ action: "list_assignments", data });
                if (mounted) render(result.assignments);
            } catch (error) {
                if (mounted) showError("Could not load assignments: " + error.message);
            }
        }

        async function loadChoices() {
            try {
                const [users, products] = await Promise.all([
                    InventoryBridge.send({ action: "get_users" }),
                    InventoryBridge.send({ action: "get_products" })
                ]);
                if (!mounted) return;
                for (const user of users.users) {
                    if (user.role !== "staff" || !user.active) continue;
                    const option = ui.el("option", `${user.fullName} (${user.username})`);
                    option.value = String(user.id);
                    $("adminAssignStaff").appendChild(option);
                }
                for (const product of products.products) {
                    const option = ui.el("option", `${product.name} (${product.sku})`);
                    option.value = String(product.id);
                    $("adminAssignProduct").appendChild(option);
                }
            } catch (error) {
                if (mounted) showError("Could not load staff and products: " + error.message);
            }
        }

        async function create(event) {
            event.preventDefault();
            showError("");
            showNotice("");
            if (!$("adminAssignStaff").value || !$("adminAssignProduct").value) {
                showError("Please choose a Staff member and a record.");
                return;
            }
            const data = {
                assignedTo: Number($("adminAssignStaff").value),
                productId: Number($("adminAssignProduct").value),
                type: $("adminAssignType").value
            };
            if ($("adminAssignType").value === "STOCK_COUNT" && $("adminAssignExpected").value.trim()) {
                data.expectedQuantity = Number($("adminAssignExpected").value);
            }
            if ($("adminAssignDue").value) data.dueDate = $("adminAssignDue").value;
            if ($("adminAssignNotes").value.trim()) data.notes = $("adminAssignNotes").value.trim();
            try {
                const created = await InventoryBridge.send({ action: "create_assignment", data });
                if (!mounted) return;
                showNotice(`Assignment #${created.id} created for ${created.assignedToName}.`);
                $("adminAssignForm").reset();
                await load();
            } catch (error) {
                if (mounted) showError(error.message);
            }
        }

        $("adminAssignForm").addEventListener("submit", create);
        $("adminAssignFilter").addEventListener("change", load);
        $("adminAssignApprovalFilter").addEventListener("change", () => {
            if ($("adminAssignApprovalFilter").value &&
                $("adminAssignFilter").value === "OPEN") {
                $("adminAssignFilter").value = "";
            }
            load();
        });
        $("adminAssignRefresh").addEventListener("click", load);
        $("adminAssignType").addEventListener("change", () => {
            $("adminAssignExpected").disabled = $("adminAssignType").value !== "STOCK_COUNT";
        });
        loadChoices();
        load();
    }

    App.registerPage("assignments", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
