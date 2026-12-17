#include "application/AssignmentService.h"

#include <algorithm>
#include <chrono>

#include "application/ServiceErrors.h"

namespace
{
    constexpr size_t kMaxAssignmentNotes = 1000;
    constexpr size_t kMaxCompletionNotes = 400;
    constexpr size_t kMaxApprovalNotes = 400;
    constexpr size_t kMaxSearchText = 400;  // 100 characters of UTF-8
    constexpr int kMaxPageSize = 500;

    std::string trim(const std::string& value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    bool has(const User& user, const char* permission)
    {
        return std::find(user.permissions.begin(), user.permissions.end(),
                         permission) != user.permissions.end();
    }

    void require(const User& user, const char* permission)
    {
        if (user.id <= 0 || !has(user, permission))
            throw ValidationError(
                "You are not authorized to perform this action.");
    }

    // A real calendar date written as YYYY-MM-DD.
    bool isDate(const std::string& value)
    {
        if (value.size() != 10 || value[4] != '-' || value[7] != '-')
            return false;
        for (size_t i = 0; i < value.size(); ++i)
            if (i != 4 && i != 7 && (value[i] < '0' || value[i] > '9'))
                return false;
        const std::chrono::year_month_day date{
            std::chrono::year(std::stoi(value.substr(0, 4))),
            std::chrono::month(std::stoi(value.substr(5, 2))),
            std::chrono::day(std::stoi(value.substr(8, 2)))};
        return date.ok() && static_cast<int>(date.year()) >= 1000;
    }

    bool validStatus(const std::string& status)
    {
        return status.empty() || status == assignment::kPending ||
               status == assignment::kInProgress ||
               status == assignment::kCompleted ||
               status == assignment::kCancelled || status == "OPEN";
    }

    bool validApprovalStatus(const std::string& status)
    {
        return status.empty() ||
               status == assignment::kApprovalNotRequired ||
               status == assignment::kApprovalPending ||
               status == assignment::kApprovalApproved ||
               status == assignment::kApprovalRejected;
    }

    void requireId(long long id)
    {
        if (id <= 0)
            throw ValidationError("A valid assignment id is required.");
    }

    void validateDates(const std::string& from, const std::string& to)
    {
        if (!from.empty() && !isDate(from))
            throw ValidationError("'From' date must be a valid YYYY-MM-DD date.");
        if (!to.empty() && !isDate(to))
            throw ValidationError("'To' date must be a valid YYYY-MM-DD date.");
        if (!from.empty() && !to.empty() && from > to)
            throw ValidationError("'From' date cannot be after 'To' date.");
    }
}

AssignmentService::AssignmentService(IAssignmentRepository& repository)
    : m_repository(repository)
{
}

StaffDashboard AssignmentService::dashboard(const User& staff)
{
    require(staff, "staff.dashboard.view");
    StaffDashboard dashboard;
    dashboard.counts = m_repository.counts(staff.id);

    AssignmentFilter open;
    open.status = "OPEN";
    open.limit = 10;
    dashboard.assigned = m_repository.listForUser(staff.id, open);

    AssignmentFilter done;
    done.status = assignment::kCompleted;
    done.limit = 5;
    dashboard.completed = m_repository.listForUser(staff.id, done);

    dashboard.recentTransactions = m_repository.report(
        staff.id, StaffReportType::Transactions, ReportFilter{}, 1, 8);
    dashboard.notifications = m_repository.notifications(staff.id);
    return dashboard;
}

std::vector<Assignment> AssignmentService::listMine(
    const User& staff, const AssignmentFilter& filter)
{
    require(staff, "staff.assignments.view");
    if (!validStatus(filter.status))
        throw ValidationError("Unknown assignment status.");
    AssignmentFilter scoped;
    scoped.status = filter.status;
    scoped.limit = std::clamp(filter.limit, 0, kMaxPageSize);
    // assignedTo is deliberately not copied: scope is the session user.
    return m_repository.listForUser(staff.id, scoped);
}

Assignment AssignmentService::getMine(const User& staff, long long assignmentId)
{
    require(staff, "staff.assignments.view");
    requireId(assignmentId);
    const auto found = m_repository.findForUser(assignmentId, staff.id);
    // The same answer for "does not exist" and "belongs to someone else".
    if (!found)
        throw NotFoundError("Assignment not found.");
    return *found;
}

Assignment AssignmentService::start(const User& staff, long long assignmentId)
{
    require(staff, "staff.assignments.complete");
    requireId(assignmentId);
    m_repository.start(assignmentId, staff.id);
    return getMine(staff, assignmentId);
}

CompletionResult AssignmentService::complete(
    const User& staff, long long assignmentId,
    const std::optional<int>& actualQuantity, std::string completionNotes,
    const std::optional<int>& expectedSystemQuantity)
{
    require(staff, "staff.assignments.complete");
    requireId(assignmentId);
    if (actualQuantity && *actualQuantity < 0)
        throw ValidationError("The counted quantity cannot be negative.");
    completionNotes = trim(completionNotes);
    if (completionNotes.size() > kMaxCompletionNotes)
        throw ValidationError("Notes must be at most 400 characters.");

    // Fail early with a precise message; the repository repeats these checks
    // inside its transaction, which is the authoritative validation.
    const Assignment current = getMine(staff, assignmentId);
    if (current.status == assignment::kCompleted)
        throw ValidationError("This assignment is already completed.");
    if (current.status == assignment::kCancelled)
        throw ValidationError("This assignment was cancelled.");
    if (current.type == assignment::kStockCount && !actualQuantity)
        throw ValidationError("Enter the counted quantity.");
    if (current.type == assignment::kReview && actualQuantity)
        throw ValidationError(
            "A review assignment does not take a counted quantity.");

    return m_repository.complete(assignmentId, staff.id, actualQuantity,
                                 completionNotes, expectedSystemQuantity);
}

std::vector<StaffRecord> AssignmentService::searchRecords(
    const User& staff, StaffRecordFilter filter)
{
    require(staff, "staff.records.search");
    filter.productName = trim(filter.productName);
    filter.sku = trim(filter.sku);
    if (filter.productName.size() > kMaxSearchText ||
        filter.sku.size() > kMaxSearchText)
        throw ValidationError("Search text is too long.");
    if (filter.categoryId < 0)
        throw ValidationError("Category id cannot be negative.");
    if (!validStatus(filter.status) || filter.status == "OPEN")
        throw ValidationError("Unknown assignment status.");
    validateDates(filter.dateFrom, filter.dateTo);
    return m_repository.searchRecords(staff.id, filter);
}

StaffRecord AssignmentService::getRecord(const User& staff, int productId)
{
    require(staff, "staff.records.search");
    if (productId <= 0)
        throw ValidationError("A valid product id is required.");
    auto record = m_repository.getRecord(staff.id, productId);
    // Unassigned products look exactly like missing ones.
    if (!record)
        throw NotFoundError("Record not found.");
    return std::move(*record);
}

std::vector<ReportOption> AssignmentService::recordCategories(
    const User& staff)
{
    require(staff, "staff.records.search");
    return m_repository.recordCategories(staff.id);
}

ReportPage AssignmentService::report(const User& staff, StaffReportType type,
                                     const ReportFilter& filter, int page,
                                     int pageSize)
{
    require(staff, "staff.reports.view");
    if (page < 1)
        throw ValidationError("Page must be 1 or greater.");
    if (pageSize < 1 || pageSize > kMaxPageSize)
        throw ValidationError("Page size must be between 1 and 500.");
    validateDates(filter.dateFrom, filter.dateTo);

    // Only the date range is honoured. Product, supplier, user and movement
    // filters of the company-wide reports are not part of the staff view.
    ReportFilter scoped;
    scoped.dateFrom = filter.dateFrom;
    scoped.dateTo = filter.dateTo;
    return m_repository.report(staff.id, type, scoped, page, pageSize);
}

Assignment AssignmentService::create(const User& actor, NewAssignment request)
{
    require(actor, "assignments.manage");
    if (request.productId <= 0)
        throw ValidationError("A product is required.");
    if (request.assignedTo <= 0)
        throw ValidationError("A Staff member is required.");
    if (request.type != assignment::kStockCount &&
        request.type != assignment::kReview)
        throw ValidationError("Assignment type must be STOCK_COUNT or REVIEW.");
    if (request.expectedQuantity && *request.expectedQuantity < 0)
        throw ValidationError("Expected quantity cannot be negative.");
    if (request.type == assignment::kReview && request.expectedQuantity)
        throw ValidationError(
            "A review assignment does not have an expected quantity.");
    request.notes = trim(request.notes);
    if (request.notes.size() > kMaxAssignmentNotes)
        throw ValidationError("Instructions must be at most 1000 characters.");
    request.dueDate = trim(request.dueDate);
    if (!request.dueDate.empty() && !isDate(request.dueDate))
        throw ValidationError("Due date must be a valid YYYY-MM-DD date.");
    // The assigner is always the authenticated user.
    request.assignedBy = actor.id;
    return m_repository.create(request);
}

std::vector<Assignment> AssignmentService::listAll(
    const User& actor, const AssignmentFilter& filter)
{
    require(actor, "assignments.manage");
    if (!validStatus(filter.status))
        throw ValidationError("Unknown assignment status.");
    if (!validApprovalStatus(filter.approvalStatus))
        throw ValidationError("Unknown stock count approval status.");
    if (filter.assignedTo < 0)
        throw ValidationError("Staff id cannot be negative.");
    return m_repository.listAll(filter);
}

void AssignmentService::cancel(const User& actor, long long assignmentId)
{
    require(actor, "assignments.manage");
    requireId(assignmentId);
    m_repository.cancel(assignmentId);
}

Assignment AssignmentService::reviewCount(const User& actor,
                                          long long assignmentId,
                                          bool approve, std::string notes)
{
    require(actor, "assignments.manage");
    requireId(assignmentId);
    notes = trim(notes);
    if (notes.size() > kMaxApprovalNotes)
        throw ValidationError("Review notes must be at most 400 characters.");
    return m_repository.reviewCount(assignmentId, actor.id, approve, notes);
}
