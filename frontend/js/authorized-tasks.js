// Authorized tasks: review an assigned task and submit it. The page never
// writes stock; it sends the counted quantity and the native host validates
// the assignment, posts the adjustment and closes the task atomically.
(function () {
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const ui = window.StaffUI;
        let mounted = true;
        let selected = null;     // the assignment shown in the panel
        let busy = false;
        cleanup = () => { mounted = false; };

        function showError(message) {
            $("taskError").textContent = message;
            $("taskError").hidden = !message;
        }

        function showResult(message) {
            $("taskResult").textContent = message;
            $("taskResult").hidden = !message;
        }

        function setBusy(value) {
            busy = value;
            $("taskSubmit").disabled = value;
            $("taskStart").disabled = value;
            $("taskConfirmOk").disabled = value;
        }

        function countedValue() {
            const text = $("taskCounted").value.trim();
            if (!/^\d+$/.test(text)) return null;
            const value = Number(text);
            return Number.isSafeInteger(value) && value <= 2147483647 ? value : null;
        }

        function updateHint() {
            if (!selected || selected.type !== "STOCK_COUNT") return;
            const counted = countedValue();
            const base = `System quantity: ${selected.currentQuantity}` +
                (selected.expectedQuantity !== null
                    ? `, expected when assigned: ${selected.expectedQuantity}` : "");
            $("taskCountHint").textContent = counted === null
                ? base
                : `${base}. Difference from system: ${ui.signed(counted - selected.currentQuantity)}`;
        }

        function renderPanel() {
            const a = selected;
            $("taskPanelEmpty").hidden = Boolean(a);
            $("taskPanelBody").hidden = !a;
            if (!a) return;

            ui.fillAssignmentDetails($("taskDetails"), a);
            const isCount = a.type === "STOCK_COUNT";
            $("taskCountField").hidden = !isCount;
            $("taskCounted").value = "";
            $("taskNotes").value = "";
            $("taskStart").hidden = a.status !== "PENDING";
            $("taskSubmit").textContent = isCount ? "Submit stock count" : "Complete review";
            updateHint();
        }

        async function select(id) {
            showError("");
            try {
                const a = await InventoryBridge.send({
                    action: "get_my_assignment", data: { id }
                });
                if (!mounted) return;
                if (!ui.isOpen(a)) {
                    showError(`Assignment #${a.id} is ${ui.statusLabel(a.status).toLowerCase()} and cannot be changed.`);
                    return;
                }
                selected = a;
                renderPanel();
                $("taskPanel").scrollIntoView({ block: "nearest" });
            } catch (error) {
                if (mounted) showError(error.message);
            }
        }

        function renderList(assignments) {
            $("taskRows").replaceChildren(...assignments.map((a) => {
                const open = ui.el("button", "Open", "secondary");
                open.type = "button";
                open.addEventListener("click", () => { showResult(""); select(a.id); });
                const tr = ui.row([a.id, `${a.productName} (${a.sku})`,
                    ui.typeLabel(a.type), Fmt.date(a.dueDate), ui.badge(a.status), open]);
                tr.lastChild.className = "actions";
                return tr;
            }));
            $("taskTable").hidden = assignments.length === 0;
            $("taskListEmpty").hidden = assignments.length > 0;
        }

        async function loadList() {
            $("taskListStatus").textContent = "Loading your assignments, one moment...";
            $("taskListStatus").hidden = false;
            try {
                const result = await InventoryBridge.send({
                    action: "list_my_assignments", data: { status: "OPEN" }
                });
                if (!mounted) return;
                renderList(result.assignments);
                if (selected && !result.assignments.some((a) => a.id === selected.id)) {
                    selected = null;
                    renderPanel();
                }
            } catch (error) {
                if (mounted) showError("Could not load your assignments: " + error.message);
            }
            if (mounted) $("taskListStatus").hidden = true;
        }

        async function startWork() {
            if (!selected || busy) return;
            setBusy(true);
            showError("");
            try {
                await InventoryBridge.send({
                    action: "start_assignment", data: { id: selected.id }
                });
                if (!mounted) return;
                const id = selected.id;
                await loadList();
                await select(id);
            } catch (error) {
                if (mounted) showError(error.message);
            } finally {
                if (mounted) setBusy(false);
            }
        }

        function requestSubmit(event) {
            event.preventDefault();
            if (!selected || busy) return;
            showError("");
            const isCount = selected.type === "STOCK_COUNT";
            let summary;
            if (isCount) {
                const counted = countedValue();
                if (counted === null) {
                    showError("Please enter the counted quantity as a whole number (0 or more).");
                    $("taskCounted").focus();
                    return;
                }
                const expected = selected.expectedQuantity === null
                    ? selected.currentQuantity : selected.expectedQuantity;
                const variance = counted - expected;
                const significant = Math.abs(variance) * 100 > expected * 10;
                const adjustment = counted - selected.currentQuantity;
                summary = significant
                    ? `Submit a count of ${counted} for ${selected.productName}? The variance from expected quantity ${expected} exceeds 10%, so the result will wait for Admin approval and stock will not change until it is approved.`
                    : adjustment === 0
                        ? `Submit a count of ${counted} for ${selected.productName}? It matches the system quantity, so stock will not change.`
                        : `Submit a count of ${counted} for ${selected.productName}? The system quantity is ${selected.currentQuantity}, so stock will be adjusted by ${ui.signed(adjustment)}.`;
            } else {
                summary = `Mark the review of ${selected.productName} as complete?`;
            }
            $("taskConfirmText").textContent = summary;
            $("taskConfirm").showModal();
        }

        async function submit() {
            $("taskConfirm").close();
            if (!selected || busy) return;
            const assignment = selected;
            const data = { id: assignment.id };
            if (assignment.type === "STOCK_COUNT") {
                data.actualQuantity = countedValue();
                data.systemQuantity = assignment.currentQuantity;
            }
            const notes = $("taskNotes").value.trim();
            if (notes) data.notes = notes;

            setBusy(true);
            showError("");
            try {
                const result = await InventoryBridge.send({
                    action: "complete_assignment", data
                });
                if (!mounted) return;
                showResult(assignment.type === "STOCK_COUNT"
                    ? (result.assignment.approvalStatus === "PENDING"
                        ? `Assignment #${result.id} completed. The significant variance is waiting for Admin approval; stock has not changed.`
                        : result.adjusted
                        ? `Assignment #${result.id} completed. Stock for ${assignment.productName} was adjusted from ${result.previousQuantity} to ${result.newQuantity}.`
                        : `Assignment #${result.id} completed. The count matched the system quantity; no adjustment was needed.`)
                    : `Assignment #${result.id} completed.`);
                selected = null;
                renderPanel();
                await loadList();
            } catch (error) {
                if (!mounted) return;
                await select(assignment.id); // show the latest stock figures
                if (mounted) showError(error.message);
            } finally {
                if (mounted) setBusy(false);
            }
        }

        $("taskForm").addEventListener("submit", requestSubmit);
        $("taskStart").addEventListener("click", startWork);
        $("taskCounted").addEventListener("input", updateHint);
        $("taskRefresh").addEventListener("click", () => { showResult(""); loadList(); });
        $("taskConfirmCancel").addEventListener("click", () => $("taskConfirm").close());
        $("taskConfirmOk").addEventListener("click", submit);

        loadList().then(() => {
            // Opened from another page ("Open" on the dashboard, etc.).
            const requested = sessionStorage.getItem("staffOpenAssignment");
            sessionStorage.removeItem("staffOpenAssignment");
            if (requested && mounted) select(Number(requested));
        });
    }

    App.registerPage("authorized-tasks", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
