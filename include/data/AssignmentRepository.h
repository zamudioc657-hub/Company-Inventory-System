#pragma once

#include "data/IAssignmentRepository.h"

class DatabaseConnection;

class AssignmentRepository : public IAssignmentRepository
{
public:
    explicit AssignmentRepository(DatabaseConnection& db);

    Assignment create(const NewAssignment& request) override;
    std::vector<Assignment> listAll(const AssignmentFilter& filter) override;
    void cancel(long long assignmentId) override;
    Assignment reviewCount(long long assignmentId, int adminId, bool approve,
                          const std::string& notes) override;

    std::vector<Assignment> listForUser(
        int userId, const AssignmentFilter& filter) override;
    std::optional<Assignment> findForUser(long long assignmentId,
                                          int userId) override;
    void start(long long assignmentId, int userId) override;
    CompletionResult complete(long long assignmentId, int userId,
                              const std::optional<int>& actualQuantity,
                              const std::string& completionNotes,
                              const std::optional<int>& expectedSystemQuantity =
                                  std::nullopt) override;

    std::vector<StaffRecord> searchRecords(
        int userId, const StaffRecordFilter& filter) override;
    std::optional<StaffRecord> getRecord(int userId, int productId) override;
    std::vector<ReportOption> recordCategories(int userId) override;

    AssignmentCounts counts(int userId) override;
    std::vector<StaffNotification> notifications(int userId) override;
    ReportPage report(int userId, StaffReportType type,
                      const ReportFilter& filter, int page,
                      int pageSize) override;

private:
    DatabaseConnection& m_db;
};
