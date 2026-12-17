// Helpers shared by the Staff pages. All text reaches the DOM through
// textContent, never innerHTML.
window.StaffUI = (function () {
    const STATUS_LABELS = {
        PENDING: "Pending",
        IN_PROGRESS: "In progress",
        COMPLETED: "Completed",
        CANCELLED: "Cancelled"
    };
    const TYPE_LABELS = {
        STOCK_COUNT: "Stock count",
        REVIEW: "Record review"
    };

    function el(tag, text, className) {
        const node = document.createElement(tag);
        if (text !== undefined && text !== null) node.textContent = String(text);
        if (className) node.className = className;
        return node;
    }

    function statusLabel(status) {
        return STATUS_LABELS[status] || status || "-";
    }

    function approvalLabel(status) {
        return {
            NOT_REQUIRED: "Not required",
            PENDING: "Awaiting Admin approval",
            APPROVED: "Approved",
            REJECTED: "Rejected"
        }[status] || status || "-";
    }

    function approvalBadge(status) {
        const style = {
            PENDING: "status-pending",
            APPROVED: "status-completed",
            REJECTED: "status-cancelled"
        }[status] || "";
        return el("span", approvalLabel(status),
            ("badge " + style).trim());
    }

    function typeLabel(type) {
        return TYPE_LABELS[type] || type || "-";
    }

    function badge(status) {
        return el("span", statusLabel(status),
            "badge status-" + String(status || "").toLowerCase().replace(/_/g, "-"));
    }

    function isOpen(assignment) {
        return assignment.status === "PENDING" || assignment.status === "IN_PROGRESS";
    }

    function signed(value) {
        if (value === null || value === undefined) return "-";
        return value > 0 ? "+" + value : String(value);
    }

    function shorten(text, length) {
        const value = String(text || "");
        return value.length > length ? value.slice(0, length - 1) + "…" : value;
    }

    // Appends one <tr> of text cells; `cells` items are strings, Nodes, or
    // [value, className] pairs.
    function row(cells) {
        const tr = document.createElement("tr");
        for (const cell of cells) {
            const [value, className] = Array.isArray(cell) ? cell : [cell, ""];
            const td = document.createElement("td");
            if (value instanceof Node) td.appendChild(value);
            else td.textContent = value === "" || value === null || value === undefined
                ? "-" : String(value);
            if (className) td.className = className;
            tr.appendChild(td);
        }
        return tr;
    }

    // Fills a <dl> with the assignment details a Staff member needs.
    function fillAssignmentDetails(list, a) {
        const pairs = [
            ["Assignment ID", a.id],
            ["Stock count reference", a.countReference],
            ["Status", statusLabel(a.status)],
            ["Task", typeLabel(a.type)],
            ["Record", `${a.productName} (${a.sku})`],
            ["Category", a.categoryName],
            ["Supplier", a.supplierName],
            ["Assigned Staff member", a.assignedToName],
            ["Assigned by", a.assignedByName],
            ["Assigned date", Fmt.dateTime(a.assignedAt)],
            ["Due date", Fmt.date(a.dueDate)],
            ["Instructions", a.notes],
            ["Current stock", `${a.currentQuantity} ${a.unit}`],
            ["Reorder level", a.reorderLevel]
        ];
        if (a.type === "STOCK_COUNT") {
            pairs.push(["Expected quantity", a.expectedQuantity]);
            pairs.push(["Counted quantity", a.actualQuantity]);
            pairs.push(["Variance", a.variance === null ? null : signed(a.variance)]);
            pairs.push(["Approval status", approvalLabel(a.approvalStatus)]);
        }
        if (a.status === "COMPLETED") {
            pairs.push(["Completed", Fmt.dateTime(a.completedAt)]);
            pairs.push(["Completion notes", a.completionNotes]);
            if (a.approvedAt) pairs.push(["Reviewed by", `${a.approvedByName} (${Fmt.dateTime(a.approvedAt)})`]);
            if (a.approvalNotes) pairs.push(["Review notes", a.approvalNotes]);
            if (a.movementId) {
                pairs.push(["Adjustment reference", a.movementReference]);
                pairs.push(["Adjustment quantity change",
                    a.movementQuantityChange === null ? null : signed(a.movementQuantityChange)]);
                pairs.push(["Adjustment date", Fmt.dateTime(a.movementAt)]);
                pairs.push(["Adjustment notes", a.movementNotes]);
            }
        }
        list.replaceChildren();
        for (const [label, value] of pairs) {
            list.append(el("dt", label),
                el("dd", value === null || value === undefined || value === ""
                    ? "-" : value));
        }
    }

    // Opens the task page with an assignment preselected.
    function openTask(assignmentId) {
        sessionStorage.setItem("staffOpenAssignment", String(assignmentId));
        window.navigateTo("authorized-tasks");
    }

    return {
        el, row, badge, statusLabel, approvalLabel, approvalBadge, typeLabel, isOpen, signed, shorten,
        fillAssignmentDetails, openTask
    };
})();
