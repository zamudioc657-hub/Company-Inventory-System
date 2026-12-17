#pragma once

#include <optional>
#include <string>
#include <vector>

#include "data/IAssignmentRepository.h"
#include "domain/User.h"

// Business rules for record assignments. Every method receives the
// authenticated `User` resolved from the session by the caller; no method
// accepts a user id from the request for staff operations, and each one
// re-checks the permission it needs (defence in depth behind the action
// authorization in AuthenticationService).
class AssignmentService
{
public:
    explicit AssignmentService(IAssignmentRepository& repository);

    // ---- Staff ----------------------------------------------------------
    StaffDashboard dashboard(const User& staff);
    std::vector<Assignment> listMine(const User& staff,
                                     const AssignmentFilter& filter);
    Assignment getMine(const User& staff, long long assignmentId);
    Assignment start(const User& staff, long long assignmentId);
    CompletionResult complete(const User& staff, long long assignmentId,
                              const std::optional<int>& actualQuantity,
                              std::string completionNotes,
                              const std::optional<int>& expectedSystemQuantity =
                                  std::nullopt);
    std::vector<StaffRecord> searchRecords(const User& staff,
                                           StaffRecordFilter filter);
    StaffRecord getRecord(const User& staff, int productId);
    std::vector<ReportOption> recordCategories(const User& staff);
    ReportPage report(const User& staff, StaffReportType type,
                      const ReportFilter& filter, int page, int pageSize);

    // ---- Administrators -------------------------------------------------
    Assignment create(const User& actor, NewAssignment request);
    std::vector<Assignment> listAll(const User& actor,
                                    const AssignmentFilter& filter);
    void cancel(const User& actor, long long assignmentId);
    Assignment reviewCount(const User& actor, long long assignmentId,
                           bool approve, std::string notes);

private:
    IAssignmentRepository& m_repository;
};
