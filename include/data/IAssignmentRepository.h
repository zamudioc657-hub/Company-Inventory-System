#pragma once

#include <optional>
#include <vector>

#include "domain/Assignment.h"

// Every staff-facing method takes the user id from the authenticated session
// and filters on it in SQL. A staff caller can therefore never read or change
// an assignment that belongs to another user, whatever ids they send.
class IAssignmentRepository
{
public:
    virtual ~IAssignmentRepository() = default;

    // Administrators.
    virtual Assignment create(const NewAssignment& request) = 0;
    virtual std::vector<Assignment> listAll(const AssignmentFilter& filter) = 0;
    virtual void cancel(long long assignmentId) = 0;
    virtual Assignment reviewCount(long long assignmentId, int adminId,
                                   bool approve,
                                   const std::string& notes) = 0;

    // Staff: scoped to `userId`.
    virtual std::vector<Assignment> listForUser(
        int userId, const AssignmentFilter& filter) = 0;
    virtual std::optional<Assignment> findForUser(
        long long assignmentId, int userId) = 0;
    virtual void start(long long assignmentId, int userId) = 0;
    // Validates, posts the stock adjustment (if the count differs) and closes
    // the assignment atomically.
    virtual CompletionResult complete(
        long long assignmentId, int userId,
        const std::optional<int>& actualQuantity,
        const std::string& completionNotes,
        const std::optional<int>& expectedSystemQuantity = std::nullopt) = 0;

    virtual std::vector<StaffRecord> searchRecords(
        int userId, const StaffRecordFilter& filter) = 0;
    virtual std::optional<StaffRecord> getRecord(int userId, int productId) = 0;
    virtual std::vector<ReportOption> recordCategories(int userId) = 0;

    virtual AssignmentCounts counts(int userId) = 0;
    virtual std::vector<StaffNotification> notifications(int userId) = 0;
    virtual ReportPage report(int userId, StaffReportType type,
                              const ReportFilter& filter, int page,
                              int pageSize) = 0;
};
