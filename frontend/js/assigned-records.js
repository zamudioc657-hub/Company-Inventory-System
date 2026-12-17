// Assigned records: the signed-in Staff member's own assignments. The native
// host filters by the authenticated session; no user id is sent from here.
(function () {
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const ui = window.StaffUI;
        let mounted = true;
        let requestNumber = 0;
        let openAssignmentId = null;
        cleanup = () => { mounted = false; };

        function showError(message) {
            $("assignedError").textContent = message;
            $("assignedError").hidden = !message;
        }

        async function showDetails(id) {
            $("assignedDialogError").hidden = true;
            $("assignedDetails").replaceChildren();
            $("assignedOpenTask").hidden = true;
            openAssignmentId = null;
            $("assignedDialog").showModal();
            try {
                const a = await InventoryBridge.send({
                    action: "get_my_assignment", data: { id }
                });
                if (!mounted) return;
                ui.fillAssignmentDetails($("assignedDetails"), a);
                if (ui.isOpen(a)) {
                    openAssignmentId = a.id;
                    $("assignedOpenTask").hidden = false;
                }
            } catch (error) {
                if (!mounted) return;
                $("assignedDialogError").textContent = error.message;
                $("assignedDialogError").hidden = false;
            }
        }

        function render(assignments) {
            $("assignedRows").replaceChildren(...assignments.map((a) => {
                const details = ui.el("button", "Open details", "secondary");
                details.type = "button";
                details.addEventListener("click", () => showDetails(a.id));
                const actions = ui.row([
                    a.id, `${a.productName} (${a.sku})`, Fmt.date(a.assignedAt),
                    ui.badge(a.status), ui.shorten(a.notes, 80), details
                ]);
                actions.lastChild.className = "actions";
                return actions;
            }));
            $("assignedTable").hidden = assignments.length === 0;
            $("assignedEmpty").hidden = assignments.length > 0;
        }

        async function load() {
            const request = ++requestNumber;
            showError("");
            $("assignedStatusLine").textContent = "Loading your assignments, one moment...";
            $("assignedStatusLine").hidden = false;
            try {
                const data = {};
                if ($("assignedStatus").value) data.status = $("assignedStatus").value;
                const result = await InventoryBridge.send({
                    action: "list_my_assignments", data
                });
                if (!mounted || request !== requestNumber) return;
                render(result.assignments);
            } catch (error) {
                if (!mounted || request !== requestNumber) return;
                $("assignedTable").hidden = true;
                $("assignedEmpty").hidden = true;
                showError("Could not load your assignments: " + error.message);
            }
            if (mounted && request === requestNumber) $("assignedStatusLine").hidden = true;
        }

        $("assignedStatus").addEventListener("change", load);
        $("assignedRefresh").addEventListener("click", load);
        $("assignedCloseDialog").addEventListener("click", () => $("assignedDialog").close());
        $("assignedOpenTask").addEventListener("click", () => {
            if (openAssignmentId !== null) ui.openTask(openAssignmentId);
        });
        load();
    }

    App.registerPage("assigned-records", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
