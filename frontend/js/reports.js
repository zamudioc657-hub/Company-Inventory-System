(function () {
    const MOVEMENT_DATES = ["Movement from", "Movement to"];
    const ADDED_DATES = ["Added from", "Added to"];
    const PERIOD_DATES = ["Period from", "Period to"];
    const ORDER_DATES = ["Ordered from", "Ordered to"];
    const COUNT_DATES = ["Counted from", "Counted to"];

    const REPORTS = {
        inventory: {
            title: "Inventory report",
            dates: ADDED_DATES,
            text: "All products and their current stock. Dates filter on when the product was added."
        },
        low_stock: {
            title: "Low stock report",
            dates: ADDED_DATES,
            text: "Active products at or below their reorder level. Dates filter on when the product was added."
        },
        stock_in: {
            title: "Stock IN report",
            dates: MOVEMENT_DATES,
            text: "Received stock. Supplier means the product's current supplier."
        },
        stock_out: {
            title: "Stock OUT report",
            dates: MOVEMENT_DATES,
            text: "Released stock. Supplier means the product's current supplier."
        },
        stock_movements: {
            title: "Stock movement report",
            dates: MOVEMENT_DATES,
            text: "Full movement history, including count adjustments. Supplier means the product's current supplier."
        },
        suppliers: {
            title: "Supplier report",
            dates: ADDED_DATES,
            text: "Supplier records. Product and category show the suppliers of matching products. Dates filter on when the supplier was added."
        },
        products: {
            title: "Product report",
            dates: ADDED_DATES,
            text: "Product details and categories. Dates filter on when the product was added."
        },
        valuation: {
            title: "Stock valuation report",
            dates: ADDED_DATES,
            text: "Current value of stock on hand at current unit prices, highest first. Dates filter on when the product was added."
        },
        out_of_stock: {
            title: "Out of stock report",
            dates: ADDED_DATES,
            text: "Active products with no stock on hand. Dates filter on when the product was added."
        },
        movement_summary: {
            title: "Inventory movement summary",
            dates: MOVEMENT_DATES,
            text: "Units received, released and adjusted, totalled by the product's current category."
        },
        product_performance: {
            title: "Product performance report",
            dates: MOVEMENT_DATES,
            text: "Products ranked by units issued in the period, including those with none. Values use current unit prices."
        },
        supplier_performance: {
            title: "Supplier performance report",
            dates: ORDER_DATES,
            text: "Purchase orders by supplier: fulfilment and average days from order to receipt. Product and category filters count only the matching order lines. Stock received without a purchase order is not included."
        },
        adjustments: {
            title: "Stock adjustment report",
            dates: MOVEMENT_DATES,
            text: "Manual and stock count adjustments. Values use current unit prices."
        },
        discrepancies: {
            title: "Inventory discrepancy report",
            dates: COUNT_DATES,
            text: "Completed stock counts that differed from the expected quantity, including pending and rejected ones. Values use current unit prices."
        },
        monthly_comparison: {
            title: "Monthly inventory comparison",
            dates: PERIOD_DATES,
            text: "Opening, incoming, outgoing, adjustments and closing stock for each whole month in the period (the last 12 months by default). Units of different products are added together; values use current unit prices."
        },
        reconciliation: {
            title: "Opening and closing stock report",
            dates: PERIOD_DATES,
            text: "For each product: opening + new products + incoming - outgoing + adjustments = closing. New products is the starting quantity of products added in the period. Leave the dates empty to cover all history; values use current unit prices."
        }
    };

    // Export and print read the report in batches of this size (server maximum).
    const BATCH_SIZE = 500;
    const MAX_EXPORT_ROWS = 50000;
    const MAX_PRINT_ROWS = 2000;

    let cleanup = null;

    // Spreadsheet programs run cells that start with these as formulas.
    function csvCell(value, numeric) {
        let text = String(value);
        if (!numeric && /^[=+\-@\t\r]/.test(text)) text = "'" + text;
        return /[",\r\n]/.test(text) ? `"${text.replace(/"/g, '""')}"` : text;
    }

    function csvLine(values, columns) {
        return values
            .map((value, i) => csvCell(value, columns && columns[i].numeric))
            .join(",") + "\r\n";
    }

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const els = {
            form: $("reportForm"),
            type: $("reportType"),
            from: $("reportFrom"),
            to: $("reportTo"),
            product: $("reportProduct"),
            category: $("reportCategory"),
            supplier: $("reportSupplier"),
            description: $("reportDescription"),
            clear: $("clearReportButton"),
            exportCsv: $("exportReportButton"),
            print: $("printReportButton"),
            error: $("reportError"),
            status: $("reportStatus"),
            empty: $("reportEmpty"),
            table: $("reportTable"),
            head: $("reportHead"),
            rows: $("reportRows"),
            pager: $("reportPager"),
            range: $("reportRange"),
            pageSize: $("reportPageSize"),
            previous: $("reportPrevious"),
            next: $("reportNext"),
            pageNumber: $("reportPageNumber"),
            printTitle: $("reportPrintTitle"),
            printDetails: $("reportPrintDetails"),
            totals: $("reportTotals")
        };

        // The query behind the table on screen. Paging, export and print use
        // it, so editing a filter without running it changes nothing.
        let applied = null;
        let shown = null;       // last page received
        let requestNumber = 0;  // ignores replies to superseded requests
        let busy = false;       // export or print in progress
        let mounted = true;

        function showError(message) {
            els.error.textContent = message;
            els.error.hidden = !message;
        }

        function showStatus(message) {
            els.status.textContent = message;
            els.status.hidden = !message;
        }

        function updateButtons() {
            const ready = !busy && shown !== null && shown.totalRows > 0;
            els.exportCsv.disabled = !ready;
            els.print.disabled = !ready;
        }

        function describeType() {
            const report = REPORTS[els.type.value];
            els.description.textContent = report.text;
            $("reportFromLabel").textContent = report.dates[0];
            $("reportToLabel").textContent = report.dates[1];
        }

        function readFilters() {
            const data = { report: els.type.value };
            if (els.from.value) data.dateFrom = els.from.value;
            if (els.to.value) data.dateTo = els.to.value;
            if (els.product.value) data.productId = Number(els.product.value);
            if (els.category.value) data.categoryId = Number(els.category.value);
            if (els.supplier.value) data.supplierId = Number(els.supplier.value);

            const labels = [];
            const [fromLabel, toLabel] = REPORTS[data.report].dates;
            if (data.dateFrom) labels.push(`${fromLabel}: ${data.dateFrom}`);
            if (data.dateTo) labels.push(`${toLabel}: ${data.dateTo}`);
            for (const [name, select] of [["Product", els.product],
                    ["Category", els.category], ["Supplier", els.supplier]]) {
                if (select.value) {
                    labels.push(`${name}: ${select.selectedOptions[0].textContent}`);
                }
            }
            return {
                data,
                title: REPORTS[data.report].title,
                filterText: labels.join("; ") || "No filters"
            };
        }

        function fetchPage(query, page, pageSize) {
            return InventoryBridge.send({
                action: "get_report",
                data: { ...query.data, page, pageSize }
            });
        }

        function tableRow(values, columns, tag) {
            const row = document.createElement("tr");
            values.forEach((value, i) => {
                const cell = document.createElement(tag);
                cell.textContent = value === "" ? "-" : value;
                if (columns[i].numeric) cell.className = "num";
                row.appendChild(cell);
            });
            return row;
        }

        function renderRows(columns, rows) {
            els.head.replaceChildren(
                tableRow(columns.map((c) => c.label), columns, "th"));
            const fragment = document.createDocumentFragment();
            for (const values of rows) {
                fragment.appendChild(tableRow(values, columns, "td"));
            }
            els.rows.replaceChildren(fragment);
        }

        function renderTotals(totals) {
            const items = totals.map(({ label, value }) => {
                const item = document.createElement("div");
                const term = document.createElement("dt");
                const detail = document.createElement("dd");
                term.textContent = label;
                detail.textContent = value;
                item.append(term, detail);
                return item;
            });
            els.totals.replaceChildren(...items);
            els.totals.hidden = items.length === 0;
        }

        function render(result) {
            renderRows(result.columns, result.rows);
            renderTotals(result.totals || []);
            const hasRows = result.totalRows > 0;
            els.table.hidden = !hasRows;
            els.empty.hidden = hasRows;
            els.pager.hidden = !hasRows;
            if (!hasRows) return;

            const pages = Math.ceil(result.totalRows / result.pageSize);
            const first = (result.page - 1) * result.pageSize + 1;
            const last = first + result.rows.length - 1;
            els.range.textContent = `Rows ${first}-${last} of ${result.totalRows}`;
            els.pageNumber.textContent = `Page ${result.page} of ${pages}`;
            els.previous.disabled = result.page <= 1;
            els.next.disabled = result.page >= pages;
        }

        function clearResults() {
            shown = null;
            els.table.hidden = true;
            els.totals.hidden = true;
            els.empty.hidden = true;
            els.pager.hidden = true;
            updateButtons();
        }

        async function loadPage(page) {
            const request = ++requestNumber;
            const query = applied;
            showError("");
            showStatus("Loading your report, one moment...");
            els.previous.disabled = true;
            els.next.disabled = true;
            try {
                const result = await fetchPage(query, page, Number(els.pageSize.value));
                if (!mounted || request !== requestNumber) return;
                // Records may have been removed since the pager was drawn.
                if (result.rows.length === 0 && result.totalRows > 0 && page > 1) {
                    await loadPage(Math.ceil(result.totalRows / result.pageSize));
                    return;
                }
                shown = result;
                render(result);
                updateButtons();
                showStatus("");
            } catch (error) {
                if (!mounted || request !== requestNumber) return;
                clearResults();
                showStatus("");
                showError("Could not load the report: " + error.message);
            }
        }

        function run() {
            applied = readFilters();
            clearResults();
            loadPage(1);
        }

        // Calls onBatch for each batch of the applied report, in order.
        async function readAll(query, limit, onBatch) {
            let total = null;
            let read = 0;
            for (let page = 1; total === null || read < total; page++) {
                const result = await fetchPage(query, page, BATCH_SIZE);
                if (!mounted || query !== applied) {
                    throw new Error("The report changed. Please try again.");
                }
                if (total === null) {
                    total = result.totalRows;
                    if (total > limit) {
                        throw new Error(`This report has ${total} rows; the limit is ${limit}. Narrow the filters.`);
                    }
                }
                if (result.totalRows !== total || (result.rows.length === 0 && read < total)) {
                    throw new Error("Records changed while reading the report. Please try again.");
                }
                onBatch(result, page);
                read += result.rows.length;
                showStatus(`Preparing ${read} of ${total} rows...`);
            }
            return total;
        }

        async function withBusy(failure, task) {
            busy = true;
            updateButtons();
            showError("");
            try {
                await task();
            } catch (error) {
                if (!mounted) return;
                showStatus("");
                showError(`${failure}: ${error.message}`);
            } finally {
                busy = false;
                if (mounted) updateButtons();
            }
        }

        function exportCsv() {
            const query = applied;
            return withBusy("Could not export", async () => {
                const parts = ["﻿"]; // lets Excel detect UTF-8
                const total = await readAll(query, MAX_EXPORT_ROWS, (result, page) => {
                    if (page === 1) {
                        parts.push(csvLine(result.columns.map((c) => c.label)));
                    }
                    for (const row of result.rows) {
                        parts.push(csvLine(row, result.columns));
                    }
                });

                const url = URL.createObjectURL(
                    new Blob(parts, { type: "text/csv;charset=utf-8" }));
                const link = document.createElement("a");
                const now = new Date();
                const day = [now.getFullYear(), now.getMonth() + 1, now.getDate()]
                    .map((n) => String(n).padStart(2, "0")).join("-");
                link.href = url;
                link.download = `${query.data.report}_${day}.csv`;
                link.click();
                setTimeout(() => URL.revokeObjectURL(url), 1000);
                showStatus(`Exported ${total} rows to ${link.download}.`);
            });
        }

        // Puts the normal paged view back after printing.
        function restoreAfterPrint() {
            if (shown) render(shown);
        }

        function printReport() {
            const query = applied;
            return withBusy("Could not print", async () => {
                let columns = [];
                const rows = [];
                await readAll(query, MAX_PRINT_ROWS, (result) => {
                    renderTotals(result.totals || []);
                    columns = result.columns;
                    rows.push(...result.rows);
                });
                renderRows(columns, rows);
                els.printTitle.textContent = query.title;
                els.printDetails.textContent =
                    `${query.filterText}. ${rows.length} rows. ` +
                    `Printed ${Fmt.now()}.`;
                showStatus("");
                window.print();
            });
        }

        function fillSelect(select, options) {
            for (const item of options) {
                const option = document.createElement("option");
                option.value = String(item.id);
                option.textContent = item.name;
                select.appendChild(option);
            }
        }

        async function loadOptions() {
            try {
                const options = await InventoryBridge.send({ action: "get_report_options" });
                if (!mounted) return;
                fillSelect(els.product, options.products);
                fillSelect(els.category, options.categories);
                fillSelect(els.supplier, options.suppliers);
            } catch (error) {
                if (mounted) showError("Could not load filter lists: " + error.message);
            }
        }

        for (const [value, report] of Object.entries(REPORTS)) {
            const option = document.createElement("option");
            option.value = value;
            option.textContent = report.title;
            els.type.appendChild(option);
        }

        els.type.addEventListener("change", () => {
            describeType();
            run();
        });
        els.form.addEventListener("submit", (event) => {
            event.preventDefault();
            run();
        });
        els.clear.addEventListener("click", () => {
            for (const input of [els.from, els.to, els.product, els.category, els.supplier]) {
                input.value = "";
            }
            run();
        });
        els.pageSize.addEventListener("change", () => loadPage(1));
        els.previous.addEventListener("click", () => loadPage(shown.page - 1));
        els.next.addEventListener("click", () => loadPage(shown.page + 1));
        els.exportCsv.addEventListener("click", exportCsv);
        els.print.addEventListener("click", printReport);
        window.addEventListener("afterprint", restoreAfterPrint);

        cleanup = () => {
            mounted = false;
            window.removeEventListener("afterprint", restoreAfterPrint);
        };

        describeType();
        loadOptions();
        run();
    }

    const reportPage = {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    };
    App.registerPage("reports", reportPage);
    App.registerPage("print-export", reportPage);
})();
