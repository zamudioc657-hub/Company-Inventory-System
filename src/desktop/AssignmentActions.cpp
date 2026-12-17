#include "desktop/AssignmentActions.h"

#include <cmath>
#include <limits>
#include <string>

#include "application/ServiceErrors.h"

namespace
{
    std::string requiredString(const json::Value& data, const char* key,
                               const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || !value->isString() || value->string.empty())
            throw ValidationError(std::string(label) + " is required.");
        return value->string;
    }

    std::string optionalString(const json::Value& data, const char* key)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return {};
        if (!value->isString())
            throw ValidationError(std::string("'") + key + "' must be text.");
        return value->string;
    }

    // Absent or null -> nullopt. Present but not a whole number -> error.
    std::optional<long long> optionalWhole(const json::Value& data,
                                           const char* key, long long minimum,
                                           long long maximum)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return std::nullopt;
        if (value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < static_cast<double>(minimum) ||
            value->number > static_cast<double>(maximum))
            throw ValidationError(std::string("'") + key +
                                  "' must be a whole number in range.");
        return static_cast<long long>(value->number);
    }

    long long requiredAssignmentId(const json::Value& data)
    {
        const auto id =
            optionalWhole(data, "id", 1, 9007199254740991LL);
        if (!id)
            throw ValidationError("A valid assignment id is required.");
        return *id;
    }

    int intOr(const json::Value& data, const char* key, int fallback,
              int maximum = std::numeric_limits<int>::max())
    {
        const auto value = optionalWhole(data, key, 0, maximum);
        return value ? static_cast<int>(*value) : fallback;
    }

    std::string optionalInt(const std::optional<int>& value)
    {
        return value ? std::to_string(*value) : "null";
    }

    template <class Items, class F>
    std::string array(const Items& items, F&& toJson)
    {
        std::string out = "[";
        bool first = true;
        for (const auto& item : items)
        {
            if (!first)
                out += ',';
            first = false;
            out += toJson(item);
        }
        return out + "]";
    }

    std::string toJson(const Assignment& a)
    {
        return "{\"id\":" + std::to_string(a.id) +
               ",\"productId\":" + std::to_string(a.productId) +
               ",\"sku\":" + json::quote(a.sku) +
               ",\"productName\":" + json::quote(a.productName) +
               ",\"categoryName\":" + json::quote(a.categoryName) +
               ",\"supplierName\":" + json::quote(a.supplierName) +
               ",\"currentQuantity\":" + std::to_string(a.currentQuantity) +
               ",\"reorderLevel\":" + std::to_string(a.reorderLevel) +
               ",\"unit\":" + json::quote(a.unit) +
               ",\"assignedTo\":" + std::to_string(a.assignedTo) +
               ",\"assignedToName\":" + json::quote(a.assignedToName) +
               ",\"assignedBy\":" + std::to_string(a.assignedBy) +
               ",\"assignedByName\":" + json::quote(a.assignedByName) +
               ",\"type\":" + json::quote(a.type) +
               ",\"status\":" + json::quote(a.status) +
               ",\"expectedQuantity\":" + optionalInt(a.expectedQuantity) +
               ",\"actualQuantity\":" + optionalInt(a.actualQuantity) +
               ",\"variance\":" + optionalInt(a.variance) +
               ",\"movementId\":" +
               (a.movementId ? std::to_string(*a.movementId) : "null") +
               ",\"countReference\":" + json::quote(a.countReference) +
               ",\"approvalStatus\":" + json::quote(a.approvalStatus) +
               ",\"approvedBy\":" +
               (a.approvedBy ? std::to_string(*a.approvedBy) : "null") +
               ",\"approvedByName\":" + json::quote(a.approvedByName) +
               ",\"approvedAt\":" + json::quote(a.approvedAt) +
               ",\"approvalNotes\":" + json::quote(a.approvalNotes) +
               ",\"movementReference\":" +
               json::quote(a.movementReference) +
               ",\"movementQuantityChange\":" +
               optionalInt(a.movementQuantityChange) +
               ",\"movementAt\":" + json::quote(a.movementAt) +
               ",\"movementNotes\":" + json::quote(a.movementNotes) +
               ",\"assignedAt\":" + json::quote(a.assignedAt) +
               ",\"dueDate\":" + json::quote(a.dueDate) +
               ",\"completedAt\":" + json::quote(a.completedAt) +
               ",\"notes\":" + json::quote(a.notes) +
               ",\"completionNotes\":" + json::quote(a.completionNotes) + "}";
    }

    std::string assignmentsJson(const std::vector<Assignment>& items)
    {
        return array(items, [](const Assignment& a) { return toJson(a); });
    }

    std::string toJson(const StaffRecord& r)
    {
        return "{\"productId\":" + std::to_string(r.productId) +
               ",\"sku\":" + json::quote(r.sku) +
               ",\"name\":" + json::quote(r.productName) +
               ",\"description\":" + json::quote(r.description) +
               ",\"categoryName\":" + json::quote(r.categoryName) +
               ",\"supplierName\":" + json::quote(r.supplierName) +
               ",\"quantity\":" + std::to_string(r.quantity) +
               ",\"reorderLevel\":" + std::to_string(r.reorderLevel) +
               ",\"unit\":" + json::quote(r.unit) +
               ",\"active\":" + (r.active ? "true" : "false") +
               ",\"assignmentCount\":" + std::to_string(r.assignmentCount) +
               ",\"lastAssignedAt\":" + json::quote(r.lastAssignedAt) +
               ",\"assignments\":" + assignmentsJson(r.assignments) + "}";
    }

    std::string pageJson(const ReportPage& report)
    {
        const std::string columns = array(
            report.columns, [](const ReportColumn& column)
            {
                return "{\"label\":" + json::quote(column.label) +
                       ",\"numeric\":" + (column.numeric ? "true" : "false") +
                       "}";
            });
        const std::string rows = array(
            report.rows, [](const std::vector<std::string>& row)
            {
                return array(row, [](const std::string& cell)
                             { return json::quote(cell); });
            });
        return "{\"columns\":" + columns + ",\"rows\":" + rows +
               ",\"totalRows\":" + std::to_string(report.totalRows) +
               ",\"page\":" + std::to_string(report.page) +
               ",\"pageSize\":" + std::to_string(report.pageSize) + "}";
    }

    StaffReportType parseReportType(const json::Value& data)
    {
        const std::string name = data.getString("report").value_or("");
        if (name == "assigned_summary") return StaffReportType::AssignedSummary;
        if (name == "completed_summary")
            return StaffReportType::CompletedSummary;
        if (name == "transactions") return StaffReportType::Transactions;
        if (name == "inventory") return StaffReportType::Inventory;
        throw ValidationError("Unknown report.");
    }
}

void registerAssignmentActions(MessageHandler& handler,
                               AssignmentServiceProvider provider,
                               AuthenticationServiceProvider authentication)
{
    // The actor always comes from the session, never from request fields.
    const auto actor = [authentication](const json::Value& data)
    {
        return authentication().requireCurrentUser(
            requiredString(data, "sessionToken", "Session"));
    };

    // ---- Staff -----------------------------------------------------------

    handler.registerAction(
        "get_staff_dashboard",
        [provider, actor](const json::Value& data) -> std::string
        {
            const StaffDashboard d = provider().dashboard(actor(data));
            return "{\"counts\":{\"total\":" + std::to_string(d.counts.total) +
                   ",\"pending\":" + std::to_string(d.counts.pending) +
                   ",\"inProgress\":" + std::to_string(d.counts.inProgress) +
                   ",\"completed\":" + std::to_string(d.counts.completed) +
                   ",\"overdue\":" + std::to_string(d.counts.overdue) +
                   "},\"assigned\":" + assignmentsJson(d.assigned) +
                   ",\"completed\":" + assignmentsJson(d.completed) +
                   ",\"recentTransactions\":" + pageJson(d.recentTransactions) +
                   ",\"notifications\":" +
                   array(d.notifications,
                         [](const StaffNotification& n)
                         {
                             return "{\"assignmentId\":" +
                                    std::to_string(n.assignmentId) +
                                    ",\"kind\":" + json::quote(n.kind) +
                                    ",\"message\":" + json::quote(n.message) +
                                    ",\"at\":" + json::quote(n.at) + "}";
                         }) +
                   "}";
        });

    handler.registerAction(
        "list_my_assignments",
        [provider, actor](const json::Value& data) -> std::string
        {
            AssignmentFilter filter;
            filter.status = optionalString(data, "status");
            return "{\"assignments\":" +
                   assignmentsJson(
                       provider().listMine(actor(data), filter)) +
                   "}";
        });

    handler.registerAction(
        "get_my_assignment",
        [provider, actor](const json::Value& data) -> std::string
        {
            return toJson(
                provider().getMine(actor(data), requiredAssignmentId(data)));
        });

    handler.registerAction(
        "start_assignment",
        [provider, actor](const json::Value& data) -> std::string
        {
            return toJson(
                provider().start(actor(data), requiredAssignmentId(data)));
        });

    handler.registerAction(
        "complete_assignment",
        [provider, actor](const json::Value& data) -> std::string
        {
            const long long id = requiredAssignmentId(data);
            const auto quantity = optionalWhole(
                data, "actualQuantity", 0,
                std::numeric_limits<int>::max());
            const auto systemQuantity = optionalWhole(
                data, "systemQuantity", 0,
                std::numeric_limits<int>::max());
            if (quantity && !systemQuantity)
                throw ValidationError(
                    "The system quantity shown with the task is required. "
                    "Reopen the task and try again.");
            const CompletionResult result = provider().complete(
                actor(data), id,
                quantity ? std::optional<int>(static_cast<int>(*quantity))
                         : std::nullopt,
                optionalString(data, "notes"),
                systemQuantity ? std::optional<int>(
                                     static_cast<int>(*systemQuantity))
                               : std::nullopt);
            return "{\"id\":" + std::to_string(result.assignment.id) +
                   ",\"adjusted\":" + (result.adjusted ? "true" : "false") +
                   ",\"previousQuantity\":" +
                   std::to_string(result.previousQuantity) +
                   ",\"newQuantity\":" + std::to_string(result.newQuantity) +
                   ",\"assignment\":" + toJson(result.assignment) + "}";
        });

    handler.registerAction(
        "search_staff_records",
        [provider, actor](const json::Value& data) -> std::string
        {
            StaffRecordFilter filter;
            filter.productName = optionalString(data, "name");
            filter.sku = optionalString(data, "sku");
            filter.categoryId = intOr(data, "categoryId", 0);
            filter.status = optionalString(data, "status");
            filter.dateFrom = optionalString(data, "dateFrom");
            filter.dateTo = optionalString(data, "dateTo");
            const auto records =
                provider().searchRecords(actor(data), std::move(filter));
            return "{\"records\":" +
                   array(records,
                         [](const StaffRecord& r)
                         {
                             StaffRecord summary = r;
                             summary.assignments.clear();
                             return toJson(summary);
                         }) +
                   "}";
        });

    handler.registerAction(
        "get_staff_record",
        [provider, actor](const json::Value& data) -> std::string
        {
            return toJson(provider().getRecord(
                actor(data), intOr(data, "productId", 0)));
        });

    handler.registerAction(
        "get_staff_filter_options",
        [provider, actor](const json::Value& data) -> std::string
        {
            return "{\"categories\":" +
                   array(provider().recordCategories(actor(data)),
                         [](const ReportOption& option)
                         {
                             return "{\"id\":" + std::to_string(option.id) +
                                    ",\"name\":" + json::quote(option.name) +
                                    "}";
                         }) +
                   "}";
        });

    handler.registerAction(
        "get_staff_report",
        [provider, actor](const json::Value& data) -> std::string
        {
            ReportFilter filter;
            filter.dateFrom = optionalString(data, "dateFrom");
            filter.dateTo = optionalString(data, "dateTo");
            return pageJson(provider().report(
                actor(data), parseReportType(data), filter,
                intOr(data, "page", 1), intOr(data, "pageSize", 50)));
        });

    // ---- Administrators ---------------------------------------------------

    handler.registerAction(
        "create_assignment",
        [provider, actor](const json::Value& data) -> std::string
        {
            NewAssignment request;
            request.productId = intOr(data, "productId", 0);
            request.assignedTo = intOr(data, "assignedTo", 0);
            request.type = optionalString(data, "type");
            if (request.type.empty())
                request.type = assignment::kStockCount;
            if (const auto expected = optionalWhole(
                    data, "expectedQuantity", 0,
                    std::numeric_limits<int>::max()))
                request.expectedQuantity = static_cast<int>(*expected);
            request.dueDate = optionalString(data, "dueDate");
            request.notes = optionalString(data, "notes");
            return toJson(provider().create(actor(data), std::move(request)));
        });

    handler.registerAction(
        "list_assignments",
        [provider, actor](const json::Value& data) -> std::string
        {
            AssignmentFilter filter;
            filter.status = optionalString(data, "status");
            filter.approvalStatus = optionalString(data, "approvalStatus");
            filter.assignedTo = intOr(data, "assignedTo", 0);
            return "{\"assignments\":" +
                   assignmentsJson(provider().listAll(actor(data), filter)) +
                   "}";
        });

    handler.registerAction(
        "review_stock_count",
        [provider, actor](const json::Value& data) -> std::string
        {
            const std::string decision = requiredString(data, "decision", "Decision");
            if (decision != "APPROVE" && decision != "REJECT")
                throw ValidationError("Decision must be APPROVE or REJECT.");
            const Assignment reviewed = provider().reviewCount(
                actor(data), requiredAssignmentId(data),
                decision == "APPROVE", optionalString(data, "notes"));
            return toJson(reviewed);
        });

    handler.registerAction(
        "cancel_assignment",
        [provider, actor](const json::Value& data) -> std::string
        {
            const long long id = requiredAssignmentId(data);
            provider().cancel(actor(data), id);
            return "{\"id\":" + std::to_string(id) + "}";
        });
}
