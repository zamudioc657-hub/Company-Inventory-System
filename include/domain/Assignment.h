#pragma once

#include <optional>
#include <string>
#include <vector>

#include "domain/Report.h"

// Valid values for Assignment::type and Assignment::status. They match the
// ENUM columns in record_assignments.
namespace assignment
{
    inline constexpr const char* kStockCount = "STOCK_COUNT";
    inline constexpr const char* kReview = "REVIEW";
    inline constexpr const char* kPending = "PENDING";
    inline constexpr const char* kInProgress = "IN_PROGRESS";
    inline constexpr const char* kCompleted = "COMPLETED";
    inline constexpr const char* kCancelled = "CANCELLED";
    inline constexpr const char* kApprovalNotRequired = "NOT_REQUIRED";
    inline constexpr const char* kApprovalPending = "PENDING";
    inline constexpr const char* kApprovalApproved = "APPROVED";
    inline constexpr const char* kApprovalRejected = "REJECTED";
}

// One unit of work: a product ("record") handed to a Staff user.
struct Assignment
{
    long long id{};
    int productId{};
    std::string sku;
    std::string productName;
    std::string categoryName;
    std::string supplierName;
    // Related inventory details (current values, not a snapshot).
    int currentQuantity{};
    int reorderLevel{};
    std::string unit;

    int assignedTo{};
    std::string assignedToName;
    int assignedBy{};
    std::string assignedByName;

    std::string type;    // assignment::kStockCount / kReview
    std::string status;  // assignment::kPending ...
    std::optional<int> expectedQuantity;
    std::optional<int> actualQuantity;
    std::optional<int> variance; // actual quantity minus expected quantity
    std::optional<long long> movementId;
    std::string countReference;
    std::string approvalStatus = assignment::kApprovalNotRequired;
    std::optional<int> approvedBy;
    std::string approvedByName;
    std::string approvedAt;
    std::string approvalNotes;
    std::string movementReference;
    std::optional<int> movementQuantityChange;
    std::string movementAt;
    std::string movementNotes;

    std::string assignedAt;
    std::string dueDate;
    std::string completedAt;
    std::string notes;
    std::string completionNotes;
};

struct NewAssignment
{
    int productId{};
    int assignedTo{};
    int assignedBy{};  // always the authenticated actor
    std::string type = assignment::kStockCount;
    std::optional<int> expectedQuantity;  // default: current stock
    std::string dueDate;                  // optional YYYY-MM-DD
    std::string notes;
};

// Filters for the assignment lists. Empty/zero means "no filter".
struct AssignmentFilter
{
    // One of the assignment::k* statuses, or "OPEN" for PENDING + IN_PROGRESS.
    std::string status;
    std::string approvalStatus;
    int assignedTo{};  // administrators only; staff queries ignore it
    int limit{};       // 0 = the repository default (500)
};

// A product the Staff user may see because it is (or was) assigned to them.
struct StaffRecord
{
    int productId{};
    std::string sku;
    std::string productName;
    std::string description;
    std::string categoryName;
    std::string supplierName;
    int quantity{};
    int reorderLevel{};
    std::string unit;
    bool active{true};
    int assignmentCount{};
    std::string lastAssignedAt;
    // The Staff user's own assignments for this product, newest first.
    std::vector<Assignment> assignments;
};

struct StaffRecordFilter
{
    std::string productName;  // substring
    std::string sku;          // substring
    int categoryId{};
    std::string status;       // status of one of the user's assignments
    std::string dateFrom;     // assigned on/after, YYYY-MM-DD
    std::string dateTo;       // assigned on/before, YYYY-MM-DD
};

struct AssignmentCounts
{
    int total{};
    int pending{};
    int inProgress{};
    int completed{};
    int overdue{};
};

struct StaffNotification
{
    long long assignmentId{};
    std::string kind;  // "new", "due_soon" or "overdue"
    std::string message;
    std::string at;
};

struct StaffDashboard
{
    AssignmentCounts counts;
    std::vector<Assignment> assigned;   // open assignments, oldest first
    std::vector<Assignment> completed;  // most recently completed
    ReportPage recentTransactions;
    std::vector<StaffNotification> notifications;
};

struct CompletionResult
{
    Assignment assignment;
    int previousQuantity{};
    int newQuantity{};
    bool adjusted{};
};

enum class StaffReportType
{
    AssignedSummary,
    CompletedSummary,
    Transactions,
    Inventory
};
