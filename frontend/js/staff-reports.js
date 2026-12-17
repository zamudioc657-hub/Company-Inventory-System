// Staff reports: a Staff-specific view of reporting. Authorization and
// scoping happen in the native host (permission staff.reports.view, rows
// limited to the signed-in user); this page only chooses a report and dates.
(function () {
    const PAGE_SIZE = 50;
    const DESCRIPTIONS = {
        assigned_summary: "Your assignments grouped by status. The date range applies to the assignment date.",
        completed_summary: "Work you have completed. The date range applies to the completion date.",
        transactions: "Stock changes posted by your completed stock counts. The date range applies to the movement date.",
        inventory: "Current inventory for the records assigned to you. The date range does not apply."
    };
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const ui = window.StaffUI;
        let mounted = true;
        let requestNumber = 0;
        let applied = null;   // { report, dateFrom, dateTo } behind the table on screen
        let current = null;   // last loaded result
        let page = 1;
        cleanup = () => { mounted = false; };

        const reportLabel = () =>
            $("staffReportType").selectedOptions[0].textContent;

        function showError(message) {
            $("staffReportError").textContent = message;
            $("staffReportError").hidden = !message;
        }

        function describe() {
            $("staffReportDescription").textContent = DESCRIPTIONS[$("staffReportType").value];
            $("staffReportFrom").disabled = $("staffReportTo").disabled =
                $("staffReportType").value === "inventory";
        }

        function csvCell(value) {
            let text = String(value ?? "");
            // Stop spreadsheet programs treating a cell as a formula.
            if (/^[=+\-@\t\r]/.test(text)) text = "'" + text;
            return '"' + text.replace(/"/g, '""') + '"';
        }

        function exportCsv() {
            if (!current) return;
            const lines = [current.columns.map((c) => csvCell(c.label)).join(",")];
            for (const row of current.rows) lines.push(row.map(csvCell).join(","));
            const blob = new Blob(["﻿" + lines.join("\r\n")], { type: "text/csv" });
            const link = document.createElement("a");
            link.href = URL.createObjectURL(blob);
            link.download = `${applied.report}-${new Date().toISOString().slice(0, 10)}.csv`;
            document.body.appendChild(link);
            link.click();
            link.remove();
            setTimeout(() => URL.revokeObjectURL(link.href), 1000);
        }

        function render(result) {
            current = result;
            const header = document.createElement("tr");
            for (const column of result.columns) {
                header.appendChild(ui.el("th", column.label, column.numeric ? "num" : ""));
            }
            $("staffReportHead").replaceChildren(header);
            $("staffReportRows").replaceChildren(...result.rows.map((values) =>
                ui.row(values.map((value, i) =>
                    [value, result.columns[i].numeric ? "num" : ""]))));

            const hasRows = result.totalRows > 0;
            $("staffReportTable").hidden = !hasRows;
            $("staffReportPager").hidden = !hasRows;
            $("staffReportEmpty").hidden = hasRows;
            $("staffReportExport").disabled = !hasRows;
            $("staffReportPrint").disabled = !hasRows;
            $("staffReportPrintTitle").textContent = reportLabel();
            $("staffReportPrintDetails").textContent =
                `Generated ${Fmt.now()}` +
                (applied.dateFrom ? ` · from ${applied.dateFrom}` : "") +
                (applied.dateTo ? ` · to ${applied.dateTo}` : "");
            if (!hasRows) return;

            const pages = Math.ceil(result.totalRows / PAGE_SIZE);
            const first = (result.page - 1) * PAGE_SIZE + 1;
            $("staffReportRange").textContent =
                `Rows ${first}-${first + result.rows.length - 1} of ${result.totalRows}`;
            $("staffReportPageNumber").textContent = `Page ${result.page} of ${pages}`;
            $("staffReportPrevious").disabled = result.page <= 1;
            $("staffReportNext").disabled = result.page >= pages;
        }

        async function load(requestedPage) {
            const request = ++requestNumber;
            showError("");
            $("staffReportStatus").textContent = "Loading report...";
            $("staffReportStatus").hidden = false;
            $("staffReportPrevious").disabled = true;
            $("staffReportNext").disabled = true;
            try {
                const result = await InventoryBridge.send({
                    action: "get_staff_report",
                    data: { ...applied, page: requestedPage, pageSize: PAGE_SIZE }
                });
                if (!mounted || request !== requestNumber) return;
                page = result.page;
                render(result);
            } catch (error) {
                if (!mounted || request !== requestNumber) return;
                $("staffReportTable").hidden = true;
                $("staffReportPager").hidden = true;
                $("staffReportEmpty").hidden = true;
                showError("Could not run the report: " + error.message);
            }
            if (mounted && request === requestNumber) $("staffReportStatus").hidden = true;
        }

        function run() {
            applied = { report: $("staffReportType").value };
            if (!$("staffReportFrom").disabled) {
                if ($("staffReportFrom").value) applied.dateFrom = $("staffReportFrom").value;
                if ($("staffReportTo").value) applied.dateTo = $("staffReportTo").value;
            }
            $("staffReportTable").hidden = true;
            $("staffReportPager").hidden = true;
            $("staffReportEmpty").hidden = true;
            load(1);
        }

        $("staffReportForm").addEventListener("submit", (event) => {
            event.preventDefault();
            run();
        });
        $("staffReportType").addEventListener("change", describe);
        $("staffReportClear").addEventListener("click", () => {
            $("staffReportFrom").value = "";
            $("staffReportTo").value = "";
            describe();
            run();
        });
        $("staffReportPrevious").addEventListener("click", () => load(page - 1));
        $("staffReportNext").addEventListener("click", () => load(page + 1));
        $("staffReportExport").addEventListener("click", exportCsv);
        $("staffReportPrint").addEventListener("click", () => window.print());

        describe();
        run();
    }

    App.registerPage("staff-reports", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
