(function () {
    let cleanup = null;

    function mount(root) {
        const $ = (id) => root.querySelector("#" + id);
        const elements = {
            error: $("customersError"),
            search: $("customerSearch"),
            loading: $("customersLoading"),
            empty: $("customersEmpty"),
            table: $("customersTable"),
            rows: $("customerRows"),
            add: $("addCustomerButton"),
            refresh: $("refreshCustomersButton"),
            details: $("customerDetails"),
            detailsTitle: $("customerDetailsTitle"),
            contact: $("customerContact"),
            closeDetails: $("closeCustomerDetails"),
            verificationForm: $("verificationForm"),
            verificationStatus: $("verificationStatus"),
            verificationMethod: $("verificationMethod"),
            verificationReference: $("verificationReference"),
            membershipForm: $("membershipForm"),
            membershipStatus: $("membershipStatus"),
            membershipType: $("membershipType"),
            membershipStartsAt: $("membershipStartsAt"),
            membershipEndsAt: $("membershipEndsAt"),
            transactionsEmpty: $("customerTransactionsEmpty"),
            transactionsTable: $("customerTransactionsTable"),
            transactionRows: $("customerTransactionRows"),
            addTransaction: $("addCustomerTransactionButton"),
            paymentsPanel: $("customerPaymentsPanel"),
            paymentsTitle: $("customerPaymentsTitle"),
            paymentRows: $("customerPaymentRows"),
            newCustomerDialog: $("newCustomerDialog"),
            newCustomerForm: $("newCustomerForm"),
            newCustomerError: $("newCustomerError"),
            transactionDialog: $("customerTransactionDialog"),
            transactionForm: $("customerTransactionForm"),
            transactionError: $("customerTransactionError"),
            transactionType: $("customerTransactionType"),
            transactionDescription: $("customerTransactionDescription"),
            transactionAmount: $("customerTransactionAmount"),
            rentalDueDateField: $("rentalDueDateField"),
            rentalDueDate: $("rentalDueDate"),
            paymentDialog: $("customerPaymentDialog"),
            paymentForm: $("customerPaymentForm"),
            paymentError: $("customerPaymentError"),
            paymentTitle: $("customerPaymentDialogTitle"),
            paymentType: $("customerPaymentType"),
            paymentAmount: $("customerPaymentAmount"),
            paymentMethod: $("customerPaymentMethod"),
            paymentStatus: $("customerPaymentStatus"),
            paymentReference: $("customerPaymentReference")
        };
        let currentCustomer = null;
        let selectedTransactionId = null;
        let searchTimer = null;
        let mounted = true;
        cleanup = () => {
            mounted = false;
            clearTimeout(searchTimer);
        };

        function showError(element, message) {
            element.textContent = message;
            element.hidden = !message;
        }

        function cell(value, className) {
            const node = document.createElement("td");
            node.textContent = value == null || value === "" ? "-" : String(value);
            if (className) node.className = className;
            return node;
        }

        function button(label, className, onClick) {
            const node = document.createElement("button");
            node.type = "button";
            node.textContent = label;
            if (className) node.className = className;
            node.addEventListener("click", onClick);
            return node;
        }

        function badge(label) {
            const node = document.createElement("span");
            node.className = "badge";
            node.textContent = label.replaceAll("_", " ");
            if (label === "CANCELLED" || label === "REJECTED" ||
                label === "FAILED" || label === "VOID") {
                node.classList.add("status-cancelled");
            } else if (label === "OPEN" || label === "PENDING" ||
                       label === "PARTIAL" || label === "PARTIALLY_REFUNDED") {
                node.classList.add("status-pending");
            }
            return node;
        }

        function addBadgeCell(row, value) {
            const td = document.createElement("td");
            td.appendChild(badge(value));
            row.appendChild(td);
        }

        async function loadCustomers() {
            showError(elements.error, "");
            elements.loading.hidden = false;
            elements.table.hidden = true;
            elements.empty.hidden = true;
            try {
                const result = await InventoryBridge.send({
                    action: "search_customers",
                    data: { query: elements.search.value.trim() }
                });
                if (!mounted) return;
                elements.rows.replaceChildren();
                for (const customer of result.customers) {
                    const row = document.createElement("tr");
                    row.append(
                        cell(`${customer.firstName} ${customer.lastName} (#${customer.id})`),
                        cell([customer.email, customer.phone].filter(Boolean).join(" · ")),
                        cell(customer.verificationStatus.replaceAll("_", " ")),
                        cell(customer.membershipStatus === "NONE"
                            ? "None" : `${customer.membershipType} · ${customer.membershipStatus}`),
                        cell(customer.createdBy)
                    );
                    const actions = document.createElement("td");
                    actions.className = "actions";
                    actions.appendChild(button(
                        "View", "secondary", () => loadCustomer(customer.id)));
                    row.appendChild(actions);
                    elements.rows.appendChild(row);
                }
                const hasCustomers = result.customers.length > 0;
                elements.table.hidden = !hasCustomers;
                elements.empty.hidden = hasCustomers;
            } catch (error) {
                if (mounted) showError(elements.error, "Could not load customers: " + error.message);
            } finally {
                if (mounted) elements.loading.hidden = true;
            }
        }

        async function loadCustomer(id) {
            showError(elements.error, "");
            try {
                const customer = await InventoryBridge.send({
                    action: "get_customer", data: { customerId: id }
                });
                if (!mounted) return;
                currentCustomer = customer;
                elements.details.hidden = false;
                elements.detailsTitle.textContent =
                    `${customer.firstName} ${customer.lastName} (#${customer.id})`;
                elements.contact.textContent =
                    [customer.email, customer.phone].filter(Boolean).join(" · ") || "No contact details";
                elements.verificationStatus.value = customer.verificationStatus;
                elements.verificationMethod.value = customer.verificationMethod || "";
                elements.verificationReference.value = customer.verificationReference || "";
                elements.membershipStatus.value = customer.membershipStatus;
                elements.membershipType.value = customer.membershipType || "";
                elements.membershipStartsAt.value = customer.membershipStartsAt || "";
                elements.membershipEndsAt.value = customer.membershipEndsAt || "";
                elements.paymentsPanel.hidden = true;
                selectedTransactionId = null;
                await loadTransactions();
                elements.details.scrollIntoView({ behavior: "smooth", block: "start" });
            } catch (error) {
                if (mounted) showError(elements.error, "Could not load customer: " + error.message);
            }
        }

        async function refreshCustomerAndList() {
            if (currentCustomer) await loadCustomer(currentCustomer.id);
            await loadCustomers();
        }

        async function loadTransactions() {
            if (!currentCustomer) return;
            const result = await InventoryBridge.send({
                action: "get_customer_transactions",
                data: { customerId: currentCustomer.id }
            });
            if (!mounted) return;
            elements.transactionRows.replaceChildren();
            for (const transaction of result.transactions) {
                const row = document.createElement("tr");
                row.append(
                    cell(transaction.receiptNumber),
                    cell(`${transaction.type}: ${transaction.description}`),
                    cell(transaction.amount, "num")
                );
                addBadgeCell(row, transaction.status);
                addBadgeCell(row, transaction.paymentStatus);
                row.append(cell(Fmt.dateTime(transaction.rentalDueDate || transaction.createdAt)));
                row.append(cell(transaction.staffName));
                const actions = document.createElement("td");
                actions.className = "actions";
                actions.appendChild(button("Payments", "secondary",
                    () => loadPayments(transaction)));
                if (transaction.status !== "CANCELLED") {
                    actions.appendChild(button("Record payment / refund", "secondary",
                        () => openPaymentForm(transaction)));
                    if (App.hasPermission("inventory.manage")) {
                        actions.appendChild(button("Record stock issue", "secondary", () => {
                            sessionStorage.setItem(
                                "customerStockIssueReference",
                                transaction.receiptNumber);
                            App.navigateTo("stock-movements");
                        }));
                    }
                    if (transaction.status === "OPEN") {
                        actions.appendChild(button("Complete", "secondary",
                            () => updateTransaction(transaction, "COMPLETED")));
                    }
                    actions.appendChild(button("Cancel", "danger",
                        () => updateTransaction(transaction, "CANCELLED")));
                }
                row.appendChild(actions);
                elements.transactionRows.appendChild(row);
            }
            const hasTransactions = result.transactions.length > 0;
            elements.transactionsTable.hidden = !hasTransactions;
            elements.transactionsEmpty.hidden = hasTransactions;
        }

        async function loadPayments(transaction) {
            try {
                const result = await InventoryBridge.send({
                    action: "get_customer_payments",
                    data: { transactionId: transaction.id }
                });
                if (!mounted) return;
                selectedTransactionId = transaction.id;
                elements.paymentsTitle.textContent =
                    `Payment history · ${transaction.receiptNumber}`;
                elements.paymentRows.replaceChildren();
                for (const payment of result.payments) {
                    const row = document.createElement("tr");
                    row.append(
                        cell(payment.type),
                        cell(payment.amount, "num"),
                        cell([payment.method, payment.reference].filter(Boolean).join(" · ")),
                    );
                    addBadgeCell(row, payment.status);
                    row.append(cell(Fmt.dateTime(payment.createdAt)), cell(payment.staffName));
                    const actions = document.createElement("td");
                    if (payment.type === "PAYMENT" && payment.status === "PENDING") {
                        actions.className = "actions";
                        actions.append(
                            button("Complete", "secondary", () =>
                                updatePayment(payment, "COMPLETED")),
                            button("Void", "secondary", () =>
                                updatePayment(payment, "VOID"))
                        );
                    } else {
                        actions.textContent = "-";
                    }
                    row.appendChild(actions);
                    elements.paymentRows.appendChild(row);
                }
                elements.paymentsPanel.hidden = false;
            } catch (error) {
                showError(elements.error, "Could not load payment history: " + error.message);
            }
        }

        async function updateTransaction(transaction, status) {
            if (status === "CANCELLED" &&
                !confirm("Cancel this transaction? Any completed customer payments must be refunded first.")) {
                return;
            }
            try {
                await InventoryBridge.send({
                    action: "update_customer_transaction_status",
                    data: { transactionId: transaction.id, status }
                });
                await loadTransactions();
                showError(elements.error, "");
            } catch (error) {
                showError(elements.error, "Could not update transaction: " + error.message);
            }
        }

        async function updatePayment(payment, status) {
            try {
                await InventoryBridge.send({
                    action: "update_customer_payment_status",
                    data: { paymentId: payment.id, status }
                });
                await refreshTransactionsAndPayments();
            } catch (error) {
                showError(elements.error, "Could not update payment status: " + error.message);
            }
        }

        async function refreshTransactionsAndPayments() {
            await loadTransactions();
            const transaction = selectedTransactionId &&
                [...elements.transactionRows.querySelectorAll("tr")].length
                ? (await InventoryBridge.send({
                    action: "get_customer_transactions",
                    data: { customerId: currentCustomer.id }
                })).transactions.find((item) => item.id === selectedTransactionId)
                : null;
            if (transaction) await loadPayments(transaction);
        }

        function openPaymentForm(transaction) {
            selectedTransactionId = transaction.id;
            elements.paymentForm.reset();
            elements.paymentType.value = "PAYMENT";
            elements.paymentStatus.value = "COMPLETED";
            elements.paymentStatus.disabled = false;
            elements.paymentTitle.textContent =
                `Record payment · ${transaction.receiptNumber}`;
            showError(elements.paymentError, "");
            elements.paymentDialog.showModal();
        }

        elements.search.addEventListener("input", () => {
            clearTimeout(searchTimer);
            searchTimer = setTimeout(loadCustomers, 250);
        });
        elements.refresh.addEventListener("click", loadCustomers);
        elements.add.addEventListener("click", () => {
            elements.newCustomerForm.reset();
            showError(elements.newCustomerError, "");
            elements.newCustomerDialog.showModal();
        });
        $("cancelNewCustomer").addEventListener("click",
            () => elements.newCustomerDialog.close());
        $("cancelCustomerTransaction").addEventListener("click",
            () => elements.transactionDialog.close());
        $("cancelCustomerPayment").addEventListener("click",
            () => elements.paymentDialog.close());
        elements.closeDetails.addEventListener("click", () => {
            elements.details.hidden = true;
            currentCustomer = null;
        });
        elements.addTransaction.addEventListener("click", () => {
            if (!currentCustomer) return;
            elements.transactionForm.reset();
            elements.rentalDueDateField.hidden = true;
            showError(elements.transactionError, "");
            elements.transactionDialog.showModal();
        });
        elements.transactionType.addEventListener("change", () => {
            elements.rentalDueDateField.hidden =
                elements.transactionType.value !== "RENTAL";
        });
        elements.paymentType.addEventListener("change", () => {
            const refund = elements.paymentType.value === "REFUND";
            elements.paymentTitle.textContent = refund ? "Record refund" : "Record payment";
            elements.paymentStatus.disabled = refund;
            if (refund) elements.paymentStatus.value = "COMPLETED";
        });

        elements.newCustomerForm.addEventListener("submit", async (event) => {
            event.preventDefault();
            showError(elements.newCustomerError, "");
            try {
                const customer = await InventoryBridge.send({
                    action: "create_customer",
                    data: {
                        firstName: $("newCustomerFirstName").value,
                        lastName: $("newCustomerLastName").value,
                        email: $("newCustomerEmail").value,
                        phone: $("newCustomerPhone").value
                    }
                });
                elements.newCustomerDialog.close();
                await loadCustomers();
                await loadCustomer(customer.id);
            } catch (error) {
                showError(elements.newCustomerError, error.message);
            }
        });

        elements.verificationForm.addEventListener("submit", async (event) => {
            event.preventDefault();
            if (!currentCustomer) return;
            try {
                await InventoryBridge.send({
                    action: "update_customer_verification",
                    data: {
                        customerId: currentCustomer.id,
                        status: elements.verificationStatus.value,
                        method: elements.verificationMethod.value,
                        reference: elements.verificationReference.value
                    }
                });
                await refreshCustomerAndList();
            } catch (error) {
                showError(elements.error, "Could not save identification check: " + error.message);
            }
        });

        elements.membershipForm.addEventListener("submit", async (event) => {
            event.preventDefault();
            if (!currentCustomer) return;
            try {
                await InventoryBridge.send({
                    action: "update_customer_membership",
                    data: {
                        customerId: currentCustomer.id,
                        type: elements.membershipType.value,
                        status: elements.membershipStatus.value,
                        startsAt: elements.membershipStartsAt.value,
                        endsAt: elements.membershipEndsAt.value
                    }
                });
                await refreshCustomerAndList();
            } catch (error) {
                showError(elements.error, "Could not save membership: " + error.message);
            }
        });

        elements.transactionForm.addEventListener("submit", async (event) => {
            event.preventDefault();
            if (!currentCustomer) return;
            showError(elements.transactionError, "");
            try {
                await InventoryBridge.send({
                    action: "create_customer_transaction",
                    data: {
                        customerId: currentCustomer.id,
                        type: elements.transactionType.value,
                        description: elements.transactionDescription.value,
                        amount: elements.transactionAmount.value,
                        rentalDueDate: elements.rentalDueDate.value
                    }
                });
                elements.transactionDialog.close();
                await loadTransactions();
            } catch (error) {
                showError(elements.transactionError, error.message);
            }
        });

        elements.paymentForm.addEventListener("submit", async (event) => {
            event.preventDefault();
            if (!selectedTransactionId) return;
            showError(elements.paymentError, "");
            try {
                await InventoryBridge.send({
                    action: "record_customer_payment",
                    data: {
                        transactionId: selectedTransactionId,
                        type: elements.paymentType.value,
                        amount: elements.paymentAmount.value,
                        method: elements.paymentMethod.value,
                        status: elements.paymentType.value === "REFUND"
                            ? "COMPLETED" : elements.paymentStatus.value,
                        reference: elements.paymentReference.value
                    }
                });
                elements.paymentDialog.close();
                await refreshTransactionsAndPayments();
            } catch (error) {
                showError(elements.paymentError, error.message);
            }
        });

        loadCustomers();
    }

    App.registerPage("customers", {
        mount,
        unmount() {
            if (cleanup) cleanup();
            cleanup = null;
        }
    });
})();
