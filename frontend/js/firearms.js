(function () {
    function mountFirearmsPage(root) {
        const $ = (id) => root.querySelector("#" + id);
        const els = {
            add: $("addFirearmButton"),
            search: $("firearmSearch"),
            filter: $("firearmStatusFilter"),
            error: $("firearmsError"),
            loading: $("firearmsLoading"),
            empty: $("firearmsEmpty"),
            table: $("firearmsTable"),
            rows: $("firearmRows"),
            formDialog: $("firearmFormDialog"),
            form: $("firearmForm"),
            formTitle: $("firearmFormTitle"),
            formError: $("firearmFormError"),
            save: $("saveFirearm"),
            detailsDialog: $("firearmDetailsDialog"),
            detailsError: $("firearmDetailsError"),
            details: $("firearmDetails"),
            eventRows: $("firearmEventRows"),
            eventDialog: $("firearmEventDialog"),
            eventForm: $("firearmEventForm"),
            eventTitle: $("firearmEventTitle"),
            eventError: $("firearmEventError"),
            eventSave: $("saveFirearmEvent"),

            issueButton: $("issueFirearmButton"),
            returnButton: $("returnFirearmButton"),

            issueDialog: $("firearmIssueDialog"),
            issueForm: $("firearmIssueForm"),
            issueError: $("firearmIssueError"),

            returnDialog: $("firearmReturnDialog"),
            returnForm: $("firearmReturnForm"),
            returnError: $("firearmReturnError"),

            issueRows: $("firearmIssueRows")
        };
        const formFields = {
            assetId: $("firearmAssetId"),
            manufacturer: $("firearmManufacturer"),
            model: $("firearmModel"),
            serialNumber: $("firearmSerial"),
            caliber: $("firearmCaliber"),
            acquisitionDate: $("firearmAcquired"),
            acquisitionSource: $("firearmSource"),
            ownership: $("firearmOwnership"),
            registrationReference: $("firearmRegistration"),
            custodyStatus: $("firearmCustodyStatus"),
            currentCustodian: $("firearmCustodian"),
            storageLocation: $("firearmLocation")
        };
        let firearms = [];
        let selected = null;
        let editingId = null;
        let eventType = null;

        const show = (element, visible) => { element.hidden = !visible; };
        const setError = (element, message) => {
            element.textContent = message || "";
            show(element, Boolean(message));
        };
        const displayValue = (value) => value || "-";

        function cell(value) {
            const element = document.createElement("td");
            element.textContent = displayValue(value);
            return element;
        }

        function button(label, onClick, className) {
            const element = document.createElement("button");
            element.type = "button";
            element.textContent = label;
            if (className) element.className = className;
            element.addEventListener("click", onClick);
            return element;
        }

        function statusLabel(value) {
            return String(value || "").replace(/_/g, " ");
        }

        function todayIso() {
            const now = new Date();
            const pad = (n) => String(n).padStart(2, "0");
            return `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())}`;
        }

        function inspectionOverdue(firearm) {
            return Boolean(firearm.nextInspectionDue) &&
                firearm.nextInspectionDue < todayIso();
        }

        // Withheld from issue for any reason the system enforces.
        function issueBlockReason(firearm) {
            if (firearm.status === "OUT_OF_SERVICE" || firearm.clearedForService === false) {
                return "Out of service: clearance required";
            }
            if (inspectionOverdue(firearm)) return "Inspection overdue";
            return "";
        }

        function inspectionCell(firearm) {
            const element = document.createElement("td");
            element.textContent = displayValue(firearm.nextInspectionDue);
            if (inspectionOverdue(firearm)) {
                const badge = document.createElement("span");
                badge.className = "badge low";
                badge.textContent = "Overdue";
                element.append(" ", badge);
            }
            return element;
        }

        function statusCell(firearm) {
            const element = document.createElement("td");
            element.textContent = statusLabel(firearm.status);
            if (firearm.status === "OUT_OF_SERVICE") {
                element.textContent = "";
                const badge = document.createElement("span");
                badge.className = "badge inactive";
                badge.textContent = "Out of service";
                element.appendChild(badge);
            }
            return element;
        }

        function render() {
            const term = els.search.value.trim().toLowerCase();
            const status = els.filter.value;
            const visible = firearms.filter((firearm) =>
                (!status || firearm.status === status) &&
                [firearm.assetId, firearm.manufacturer, firearm.model,
                    firearm.serialNumber, firearm.caliber,
                    firearm.currentCustodian, firearm.storageLocation]
                    .some((value) => String(value || "").toLowerCase().includes(term)));
            els.rows.replaceChildren();
            show(els.table, visible.length > 0);
            show(els.empty, visible.length === 0 && !els.error.textContent);

            for (const firearm of visible) {
                const row = document.createElement("tr");
                row.append(
                    cell(firearm.assetId),
                    cell(`${firearm.manufacturer} ${firearm.model}`),
                    cell(firearm.serialNumber),
                    cell(firearm.caliber),
                    statusCell(firearm),
                    cell(statusLabel(firearm.custodyStatus)),
                    cell(firearm.currentCustodian),
                    cell(firearm.storageLocation),
                    inspectionCell(firearm)
                );
                const actions = document.createElement("td");
                actions.className = "actions";
                actions.appendChild(button("Details", () => openDetails(firearm.id)));
                row.appendChild(actions);
                els.rows.appendChild(row);
            }
        }

        async function loadFirearms() {
            setError(els.error, "");
            show(els.loading, true);
            show(els.table, false);
            show(els.empty, false);
            try {
                const result = await InventoryBridge.send({ action: "list_firearms" });
                firearms = Array.isArray(result.firearms) ? result.firearms : [];
            } catch (error) {
                firearms = [];
                setError(els.error, "Could not load the firearm registry: " + error.message);
            } finally {
                show(els.loading, false);
            }
            render();
        }

        function resetForm(firearm) {
            editingId = firearm ? firearm.id : null;
            els.form.reset();
            for (const [key, input] of Object.entries(formFields)) {
                input.value = firearm ? (firearm[key] || "") : "";
            }
            if (!firearm) {
                formFields.custodyStatus.value = "IN_STORAGE";
                formFields.acquisitionDate.value =
                    new Date().toISOString().slice(0, 10);
            }
            els.formTitle.textContent = firearm ? "Edit firearm details" : "Register firearm";
            els.save.textContent = firearm ? "Save changes" : "Register firearm";
            setError(els.formError, "");
        }

        function openForm(firearm) {
            resetForm(firearm);
            els.formDialog.showModal();
        }

        function appendDetail(label, value) {
            const term = document.createElement("dt");
            term.textContent = label;
            const description = document.createElement("dd");
            description.textContent = displayValue(value);
            els.details.append(term, description);
        }

        function renderEvents(events) {
            els.eventRows.replaceChildren();
            for (const event of events || []) {
                const row = document.createElement("tr");
                row.append(
                    cell(Fmt.dateTime(event.occurredAt)),
                    cell(statusLabel(event.type)),
                    cell(event.previousValue),
                    cell(event.newValue),
                    cell(event.reference),
                    cell(event.details),
                    cell(event.performedBy)
                );
                els.eventRows.appendChild(row);
            }
        }

        function renderIssues(issues) {
            els.issueRows.replaceChildren();

            for (const issue of issues || []) {
                const row = document.createElement("tr");

                row.append(
                    cell(issue.issuedTo),
                    cell(issue.issuedBy),
                    cell(Fmt.dateTime(issue.issuedAt)),
                    cell(Fmt.dateTime(issue.returnedAt)),
                    cell(issue.receivedBy),
                    cell(statusLabel(issue.returnCondition)),
                    cell([
                        issue.issueRemarks,
                        issue.returnRemarks
                    ].filter(Boolean).join(" / "))
                );

                els.issueRows.appendChild(row);
            }
        }

        function renderDetails(firearm) {
            selected = firearm;
            els.details.replaceChildren();
            appendDetail("Internal asset ID", firearm.assetId);
            appendDetail("Manufacturer", firearm.manufacturer);
            appendDetail("Model", firearm.model);
            appendDetail("Serial number", firearm.serialNumber);
            appendDetail("Caliber", firearm.caliber);
            appendDetail("Acquisition date", Fmt.date(firearm.acquisitionDate, ""));
            appendDetail("Supplier / acquisition source", firearm.acquisitionSource);
            appendDetail("Ownership", firearm.ownership);
            appendDetail("Registration / license reference", firearm.registrationReference);
            appendDetail("Asset status", statusLabel(firearm.status));
            appendDetail("Custody status", statusLabel(firearm.custodyStatus));
            appendDetail("Current custodian", firearm.currentCustodian);
            appendDetail("Storage location", firearm.storageLocation);
            appendDetail("Cleared for issue",
                issueBlockReason(firearm) ? "No - " + issueBlockReason(firearm) : "Yes");
            appendDetail("Last inspection date", Fmt.date(firearm.lastInspectionDate, ""));
            appendDetail("Next inspection due",
                firearm.nextInspectionDue +
                (inspectionOverdue(firearm) ? " (overdue)" : ""));
            appendDetail("Inspection result",
                firearm.lastInspectionResult
                    ? statusLabel(firearm.lastInspectionResult)
                    : (firearm.lastInspectionDate ? "Not recorded" : ""));
            appendDetail("Inspector", firearm.lastInspectedBy);
            appendDetail("Maintenance status", statusLabel(firearm.maintenanceStatus));
            appendDetail("Maintenance completed", Fmt.date(firearm.maintenanceCompletedDate, ""));
            appendDetail("Passing inspection still required",
                firearm.status === "OUT_OF_SERVICE" || firearm.clearedForService === false
                    ? (firearm.reinspectionRequired ? "Yes" : "No")
                    : "");
            appendDetail("Last cleared for service by", firearm.clearedBy);
            appendDetail("Last cleared at", Fmt.dateTime(firearm.clearedAt, ""));
            appendDetail("Created", Fmt.dateTime(firearm.createdAt, ""));
            appendDetail("Updated", Fmt.dateTime(firearm.updatedAt, ""));
            renderEvents(firearm.events);

            const activeIssue = (firearm.issues || [])
                .find(issue => !issue.returnedAt);

            const blockReason = issueBlockReason(firearm);
            const canIssue =
                firearm.status === "ACTIVE" &&
                firearm.custodyStatus === "IN_STORAGE" &&
                !blockReason;

            els.issueButton.disabled = !canIssue;
            els.issueButton.title = blockReason;

            els.returnButton.disabled =
                firearm.custodyStatus !== "ISSUED" ||
                !activeIssue;

            renderIssues(firearm.issues);

            const closed = firearm.status === "DISPOSED" ||
                firearm.status === "TRANSFERRED";
            for (const control of els.detailsDialog.querySelectorAll("[data-event]")) {
                const outOfService = firearm.status === "OUT_OF_SERVICE";
                control.disabled = closed || firearm.status === "LOST";
                if (control.dataset.event === "status") {
                    control.disabled = closed;
                } else if (control.dataset.event === "inspection" ||
                    control.dataset.event === "maintenance") {
                    control.disabled = closed;
                } else if (control.dataset.event === "custody") {
                    control.disabled = closed || (!outOfService && firearm.status !== "ACTIVE");
                } else if (control.dataset.event === "clearance") {
                    // Only an out-of-service firearm can be cleared, and only
                    // by a user holding the clearance permission.
                    const allowed = App.hasPermission("firearms.clear_service");
                    control.hidden = !allowed;
                    control.disabled = !outOfService ||
                        firearm.maintenanceStatus === "PENDING" ||
                        firearm.maintenanceStatus === "IN_PROGRESS" ||
                        Boolean(firearm.reinspectionRequired);
                    control.title = control.disabled
                        ? "Complete maintenance and record a passing inspection first."
                        : "";
                } else if (control.dataset.event === "transfer") {
                    control.disabled = closed || outOfService ||
                        firearm.status !== "ACTIVE" ||
                        firearm.custodyStatus === "ISSUED";
                } else if (control.dataset.event === "disposal") {
                    control.disabled = closed ||
                        (firearm.status !== "ACTIVE" && !outOfService) ||
                        firearm.custodyStatus === "ISSUED";
                }
            }
            $("editFirearmButton").disabled = closed;
            setError(els.detailsError, "");
        }

        async function openDetails(id) {
            setError(els.detailsError, "");
            try {
                const firearm = await InventoryBridge.send({
                    action: "get_firearm", data: { id }
                });
                renderDetails(firearm);
                els.detailsDialog.showModal();
            } catch (error) {
                setError(els.error, "Could not load firearm details: " + error.message);
            }
        }

        els.add.addEventListener("click", () => openForm(null));
        $("cancelFirearmForm").addEventListener("click", () => els.formDialog.close());
        $("closeFirearmDetails").addEventListener("click", () => els.detailsDialog.close());
        $("editFirearmButton").addEventListener("click", () => {
            const firearm = selected;
            els.detailsDialog.close();
            openForm(firearm);
        });
        els.search.addEventListener("input", render);
        els.filter.addEventListener("change", render);

        els.form.addEventListener("submit", async (event) => {
            event.preventDefault();
            setError(els.formError, "");
            const data = Object.fromEntries(
                Object.entries(formFields).map(([key, input]) => [key, input.value.trim()]));
            data.status = editingId && selected ? selected.status : "ACTIVE";
            const action = editingId ? "update_firearm" : "create_firearm";
            if (editingId) data.id = editingId;
            els.save.disabled = true;
            try {
                await InventoryBridge.send({ action, data });
                els.formDialog.close();
                await loadFirearms();
                if (selected && editingId) await openDetails(editingId);
            } catch (error) {
                setError(els.formError, error.message);
            } finally {
                els.save.disabled = false;
            }
        });

        const eventTitles = {
            custody: "Change custody",
            status: "Change asset status",
            inspection: "Record inspection",
            maintenance: "Record maintenance",
            clearance: "Clear firearm for service",
            transfer: "Transfer ownership",
            disposal: "Record disposal"
        };

        function prepareEvent(type) {
            eventType = type;
            els.eventForm.reset();
            els.eventTitle.textContent = eventTitles[type];
            setError(els.eventError, "");
            for (const id of ["eventCustodyFields", "eventStatusFields",
                "eventDateFields", "eventTransferFields", "eventReferenceField",
                "eventInspectionFields", "eventMaintenanceFields",
                "eventClearanceFields"]) {
                show($(id), false);
            }
            if (type === "custody") {
                show($("eventCustodyFields"), true);
                $("eventCustodyStatus").value = selected.custodyStatus;
                $("eventCustodian").value = selected.currentCustodian;
                $("eventLocation").value = selected.storageLocation;
            } else if (type === "status") {
                show($("eventStatusFields"), true);
                $("eventStatus").value = selected.status;
            } else if (type === "inspection" || type === "maintenance") {
                show($("eventDateFields"), true);
                $("eventDateLabel").textContent =
                    type === "inspection" ? "Inspection date *" : "Maintenance date *";
                $("eventDate").value = new Date().toISOString().slice(0, 10);
                show($("eventReferenceField"), true);
                $("eventReferenceLabel").textContent = "Reference";
                if (type === "inspection") {
                    show($("eventInspectionFields"), true);
                    $("eventInspectionResult").value = "PASS";
                    $("eventNextInspection").value = "";
                } else {
                    show($("eventMaintenanceFields"), true);
                    $("eventMaintenanceStatus").value =
                        selected.maintenanceStatus === "PENDING" ||
                        selected.maintenanceStatus === "IN_PROGRESS"
                            ? selected.maintenanceStatus : "PENDING";
                }
            } else if (type === "clearance") {
                show($("eventClearanceFields"), true);
            } else if (type === "transfer") {
                show($("eventTransferFields"), true);
            } else if (type === "disposal") {
                show($("eventReferenceField"), true);
                $("eventReferenceLabel").textContent = "Disposal reference";
            }
            $("eventNotes").value = "";
            els.eventDialog.showModal();
        }

        for (const control of els.detailsDialog.querySelectorAll("[data-event]")) {
            control.addEventListener("click", () => prepareEvent(control.dataset.event));
        }
        $("cancelFirearmEvent").addEventListener("click", () => els.eventDialog.close());

        els.eventForm.addEventListener("submit", async (event) => {
            event.preventDefault();
            setError(els.eventError, "");
            const data = { id: selected.id, notes: $("eventNotes").value.trim() };
            const actions = {
                custody: () => {
                    data.custodyStatus = $("eventCustodyStatus").value;
                    data.currentCustodian = $("eventCustodian").value.trim();
                    data.storageLocation = $("eventLocation").value.trim();
                    return "record_firearm_custody";
                },
                status: () => {
                    data.status = $("eventStatus").value;
                    return "record_firearm_status";
                },
                inspection: () => {
                    data.date = $("eventDate").value;
                    data.result = $("eventInspectionResult").value;
                    data.nextDueDate = $("eventNextInspection").value;
                    data.reference = $("eventReference").value.trim();
                    return "record_firearm_inspection";
                },
                maintenance: () => {
                    data.date = $("eventDate").value;
                    data.maintenanceStatus = $("eventMaintenanceStatus").value;
                    data.reference = $("eventReference").value.trim();
                    return "record_firearm_maintenance";
                },
                clearance: () => "clear_firearm_service",
                transfer: () => {
                    data.newOwner = $("eventNewOwner").value.trim();
                    data.registrationReference = $("eventRegistration").value.trim();
                    return "transfer_firearm";
                },
                disposal: () => {
                    data.reference = $("eventReference").value.trim();
                    return "dispose_firearm";
                }
            };
            els.eventSave.disabled = true;
            try {
                const action = actions[eventType]();
                await InventoryBridge.send({ action, data });
                els.eventDialog.close();
                await loadFirearms();
                await openDetails(selected.id);
            } catch (error) {
                setError(els.eventError, error.message);
            } finally {
                els.eventSave.disabled = false;
            }
        });

        els.issueButton.addEventListener("click", () => {
            if (!selected) return;

            els.issueForm.reset();
            setError(els.issueError, "");

            els.issueDialog.showModal();
        });

        els.issueForm.addEventListener("submit", async event => {
            event.preventDefault();

            if (!selected) return;

            const submitButton =
                els.issueForm.querySelector('[type="submit"]');

            submitButton.disabled = true;

            try {
                await InventoryBridge.send({
                    action: "issue_firearm",
                    data: {
                        firearmId: selected.id,
                        issuedTo: $("issueRecipient").value.trim(),
                        storageLocation:
                            $("issueLocation").value.trim(),
                        remarks: $("issueRemarks").value.trim()
                    }
                });

                els.issueDialog.close();

                await loadFirearms();
                await openDetails(selected.id);

            } catch (error) {
                setError(els.issueError, error.message);
            } finally {
                submitButton.disabled = false;
            }
        });

        els.returnButton.addEventListener("click", () => {
            if (!selected) return;

            const activeIssue = (selected.issues || [])
                .find(issue => !issue.returnedAt);

            if (!activeIssue) return;

            els.returnForm.reset();
            setError(els.returnError, "");

            els.returnDialog.showModal();
        });

        els.returnForm.addEventListener("submit", async event => {
            event.preventDefault();

            if (!selected) return;

            const activeIssue = (selected.issues || [])
                .find(issue => !issue.returnedAt);

            if (!activeIssue) {
                setError(
                    els.returnError,
                    "No active issuance record exists."
                );
                return;
            }

            const submitButton =
                els.returnForm.querySelector('[type="submit"]');

            submitButton.disabled = true;

            try {
                await InventoryBridge.send({
                    action: "return_firearm",
                    data: {
                        issueId: activeIssue.id,
                        returnCondition:
                            $("returnCondition").value,
                        storageLocation:
                            $("returnLocation").value.trim(),
                        remarks:
                            $("returnRemarks").value.trim()
                    }
                });

                els.returnDialog.close();

                await loadFirearms();
                await openDetails(selected.id);

            } catch (error) {
                setError(els.returnError, error.message);
            } finally {
                submitButton.disabled = false;
            }
        });

        $("cancelFirearmIssue").addEventListener(
            "click",
            () => els.issueDialog.close()
        );

        $("cancelFirearmReturn").addEventListener(
            "click",
            () => els.returnDialog.close()
        );

        loadFirearms();
        return {
            unmount() {
                for (const dialog of [els.formDialog, els.detailsDialog, els.eventDialog,
                    els.issueDialog, els.returnDialog]) {
                    if (dialog.open) dialog.close();
                }
            }
        };
    }

    App.registerPage("firearms", { mount: mountFirearmsPage });
})();
