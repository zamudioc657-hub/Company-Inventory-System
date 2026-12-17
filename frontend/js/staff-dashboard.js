// Staff dashboard: daily work first. Everything comes from the native host,
// which scopes every figure to the signed-in Staff member.
App.registerPage("staff-dashboard", {
    mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const ui = window.StaffUI;
        let alive = true;
        this._stop = () => { alive = false; };

        function fill(rowsId, tableId, emptyId, items, toCells) {
            $(rowsId).replaceChildren(...items.map((item) => ui.row(toCells(item))));
            $(tableId).hidden = items.length === 0;
            $(emptyId).hidden = items.length > 0;
        }

        function renderNotifications(items) {
            const list = $("staffNotes");
            list.replaceChildren(...items.map((note) => {
                const li = ui.el("li", "", "notice notice-" + note.kind);
                li.appendChild(ui.el("span", note.message));
                const open = ui.el("button", "Open", "secondary");
                open.type = "button";
                open.addEventListener("click", () => ui.openTask(note.assignmentId));
                li.appendChild(open);
                return li;
            }));
            $("staffNoteEmpty").hidden = items.length > 0;
        }

        function render(d) {
            $("staffStatTotal").textContent = d.counts.total;
            $("staffStatOpen").textContent = d.counts.pending + d.counts.inProgress;
            $("staffStatOpenDetail").textContent =
                `${d.counts.pending} pending, ${d.counts.inProgress} in progress`;
            $("staffStatDone").textContent = d.counts.completed;
            $("staffStatOverdue").textContent = d.counts.overdue;

            fill("staffOpenRows", "staffOpenTable", "staffOpenEmpty", d.assigned, (a) => {
                const open = ui.el("button", "Open", "secondary");
                open.type = "button";
                open.addEventListener("click", () => ui.openTask(a.id));
                return [a.id, `${a.productName} (${a.sku})`, ui.typeLabel(a.type),
                    Fmt.date(a.dueDate), ui.badge(a.status), open];
            });
            fill("staffDoneRows", "staffDoneTable", "staffDoneEmpty", d.completed, (a) => [
                a.countReference || `#${a.id}`, `${a.productName} (${a.sku})`, ui.typeLabel(a.type),
                [a.type === "STOCK_COUNT" ? a.expectedQuantity : "-", "num"],
                [a.type === "STOCK_COUNT" ? a.actualQuantity : "-", "num"],
                [a.type === "STOCK_COUNT" ? ui.signed(a.variance) : "-", "num"],
                ui.approvalBadge(a.approvalStatus),
                Fmt.dateTime(a.completedAt)]);
            // Report columns: Date, Assignment, SKU, Product, Type, Change, ...
            fill("staffTxRows", "staffTxTable", "staffTxEmpty",
                d.recentTransactions.rows, (r) => [
                    r[0], `${r[3]} (${r[2]})`, [ui.signed(Number(r[5])), "num"]]);
            renderNotifications(d.notifications);
        }

        async function load() {
            $("staffDashError").hidden = true;
            $("staffDashLoading").hidden = false;
            $("staffDashBody").hidden = true;
            try {
                const d = await InventoryBridge.send({ action: "get_staff_dashboard" });
                if (!alive) return;
                render(d);
                $("staffDashBody").hidden = false;
            } catch (e) {
                if (!alive) return;
                $("staffDashError").textContent = "Could not load your dashboard: " + e.message;
                $("staffDashError").hidden = false;
            } finally {
                if (alive) $("staffDashLoading").hidden = true;
            }
        }

        $("staffDashRefresh").addEventListener("click", load);
        load();
    },

    unmount() {
        if (this._stop) this._stop();
    }
});
