(function () {
    const PAGE_SIZE = 50;
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const inputs = {
            dateFrom: $("transactionFrom"),
            dateTo: $("transactionTo"),
            type: $("transactionType"),
            userId: $("transactionUserId"),
            productId: $("transactionProduct"),
            reference: $("transactionReference")
        };

        let applied = {};       // filters behind the table on screen
        let page = 1;
        let requestNumber = 0;  // ignores replies to superseded requests
        let mounted = true;
        cleanup = () => { mounted = false; };

        function showError(message) {
            $("transactionError").textContent = message;
            $("transactionError").hidden = !message;
        }

        function element(tag, text, className) {
            const node = document.createElement(tag);
            node.textContent = text;
            if (className) node.className = className;
            return node;
        }

        function showDetails(columns, values) {
            const list = $("transactionDetails");
            list.replaceChildren();
            columns.forEach((column, i) => {
                list.append(element("dt", column.label),
                    element("dd", values[i] || "-"));
            });
            $("transactionDialog").showModal();
        }

        function render(result) {
            const header = document.createElement("tr");
            for (const column of result.columns) {
                header.appendChild(element("th", column.label, column.numeric ? "num" : ""));
            }
            header.appendChild(element("th", "Actions"));
            $("transactionHead").replaceChildren(header);

            $("transactionRows").replaceChildren(...result.rows.map((values) => {
                const row = document.createElement("tr");
                values.forEach((value, i) => {
                    row.appendChild(element("td", value || "-",
                        result.columns[i].numeric ? "num" : ""));
                });
                const view = element("button", "View", "secondary");
                view.type = "button";
                view.addEventListener("click", () => showDetails(result.columns, values));
                const actions = element("td", "", "actions");
                actions.appendChild(view);
                row.appendChild(actions);
                return row;
            }));

            const hasRows = result.totalRows > 0;
            $("transactionTable").hidden = !hasRows;
            $("transactionPager").hidden = !hasRows;
            $("transactionEmpty").hidden = hasRows;
            if (!hasRows) return;

            const pages = Math.ceil(result.totalRows / PAGE_SIZE);
            const first = (result.page - 1) * PAGE_SIZE + 1;
            $("transactionRange").textContent =
                `Rows ${first}-${first + result.rows.length - 1} of ${result.totalRows}`;
            $("transactionPageNumber").textContent = `Page ${result.page} of ${pages}`;
            $("transactionPrevious").disabled = result.page <= 1;
            $("transactionNext").disabled = result.page >= pages;
        }

        async function load(requestedPage) {
            const request = ++requestNumber;
            showError("");
            $("transactionStatus").textContent = "Loading transactions...";
            $("transactionStatus").hidden = false;
            $("transactionPrevious").disabled = true;
            $("transactionNext").disabled = true;
            try {
                const result = await InventoryBridge.send({
                    action: "get_transactions",
                    data: { ...applied, page: requestedPage, pageSize: PAGE_SIZE }
                });
                if (!mounted || request !== requestNumber) return;
                page = result.page;
                render(result);
            } catch (error) {
                if (!mounted || request !== requestNumber) return;
                $("transactionTable").hidden = true;
                $("transactionPager").hidden = true;
                $("transactionEmpty").hidden = true;
                showError("Could not load transactions: " + error.message);
            }
            $("transactionStatus").hidden = true;
        }

        function search() {
            applied = {};
            for (const [key, input] of Object.entries(inputs)) {
                const value = input.value.trim();
                if (value) applied[key] =
                    key === "productId" || key === "userId"
                        ? Number(value) : value;
            }
            $("transactionTable").hidden = true;
            $("transactionPager").hidden = true;
            $("transactionEmpty").hidden = true;
            load(1);
        }

        async function loadProducts() {
            try {
                // Inactive products still have history.
                const result = await InventoryBridge.send({
                    action: "get_products",
                    data: { includeInactive: true }
                });
                if (!mounted) return;
                for (const product of result.products) {
                    const option = element("option", `${product.name} (${product.sku})`);
                    option.value = String(product.id);
                    inputs.productId.appendChild(option);
                }
            } catch (error) {
                if (mounted) showError("Could not load the product list: " + error.message);
            }
        }

        $("transactionForm").addEventListener("submit", (event) => {
            event.preventDefault();
            search();
        });
        $("clearTransactionsButton").addEventListener("click", () => {
            for (const input of Object.values(inputs)) input.value = "";
            search();
        });
        $("refreshTransactionsButton").addEventListener("click", () => load(page));
        $("transactionPrevious").addEventListener("click", () => load(page - 1));
        $("transactionNext").addEventListener("click", () => load(page + 1));
        $("closeTransactionButton").addEventListener("click",
            () => $("transactionDialog").close());

        loadProducts();
        search();
    }

    App.registerPage("transactions", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
