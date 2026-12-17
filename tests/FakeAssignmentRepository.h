#pragma once

#include <algorithm>
#include <map>
#include <stdexcept>
#include <vector>

#include "data/IAssignmentRepository.h"

// In-memory stand-in that applies the same ownership rule as the SQL: every
// staff method only sees rows whose assignedTo equals the supplied user id.
class FakeAssignmentRepository : public IAssignmentRepository
{
public:
    struct Product
    {
        std::string sku;
        std::string name;
        int quantity{};
        bool active{true};
    };

    std::map<int, Product> products;
    std::vector<Assignment> assignments;
    int adjustments = 0;       // stock adjustments posted
    int lastUserIdSeen = 0;    // user id passed to the latest staff call

    Assignment& add(int id, int productId, int assignedTo,
                    const std::string& type = assignment::kStockCount,
                    const std::string& status = assignment::kPending)
    {
        Assignment a;
        a.id = id;
        a.productId = productId;
        a.sku = products.at(productId).sku;
        a.productName = products.at(productId).name;
        a.assignedTo = assignedTo;
        a.assignedBy = 1;
        a.type = type;
        a.status = status;
        if (type == assignment::kStockCount)
            a.countReference = "SC-" + std::to_string(id);
        if (type == assignment::kStockCount)
            a.expectedQuantity = products.at(productId).quantity;
        assignments.push_back(a);
        return assignments.back();
    }

    Assignment* find(long long id)
    {
        for (Assignment& a : assignments)
            if (a.id == id)
                return &a;
        return nullptr;
    }

    // ---- administrators ----
    Assignment create(const NewAssignment& request) override
    {
        Assignment a;
        a.id = static_cast<long long>(assignments.size()) + 100;
        a.productId = request.productId;
        a.assignedTo = request.assignedTo;
        a.assignedBy = request.assignedBy;
        a.type = request.type;
        a.status = assignment::kPending;
        if (request.type == assignment::kStockCount)
            a.countReference = "SC-" + std::to_string(a.id);
        a.expectedQuantity = request.expectedQuantity
                                 ? request.expectedQuantity
                                 : std::optional<int>(
                                       products.at(request.productId).quantity);
        a.notes = request.notes;
        assignments.push_back(a);
        return a;
    }

    std::vector<Assignment> listAll(const AssignmentFilter&) override
    {
        return assignments;
    }

    void cancel(long long id) override
    {
        Assignment* a = find(id);
        if (!a || (a->status != assignment::kPending &&
                   a->status != assignment::kInProgress))
            throw std::runtime_error("Only an existing open assignment can be cancelled.");
        a->status = assignment::kCancelled;
    }

    Assignment reviewCount(long long id, int adminId, bool approve,
                           const std::string& notes) override
    {
        Assignment* a = find(id);
        if (!a || a->type != assignment::kStockCount ||
            a->status != assignment::kCompleted ||
            a->approvalStatus != assignment::kApprovalPending)
            throw std::runtime_error(
                "Only a completed stock count awaiting approval can be reviewed.");
        Product& product = products.at(a->productId);
        if (approve && a->actualQuantity &&
            *a->actualQuantity != product.quantity)
        {
            a->movementId = id;
            a->movementReference = a->countReference;
            a->movementQuantityChange = *a->actualQuantity - product.quantity;
            product.quantity = *a->actualQuantity;
            ++adjustments;
        }
        a->approvalStatus = approve ? assignment::kApprovalApproved
                                    : assignment::kApprovalRejected;
        a->approvedBy = adminId;
        a->approvedByName = "Admin";
        a->approvedAt = "2026-01-01 12:00:00";
        a->approvalNotes = notes;
        return *a;
    }

    // ---- staff ----
    std::vector<Assignment> listForUser(int userId,
                                        const AssignmentFilter& filter) override
    {
        lastUserIdSeen = userId;
        std::vector<Assignment> out;
        for (const Assignment& a : assignments)
        {
            if (a.assignedTo != userId)
                continue;
            if (filter.status == "OPEN" &&
                a.status != assignment::kPending &&
                a.status != assignment::kInProgress)
                continue;
            if (!filter.status.empty() && filter.status != "OPEN" &&
                a.status != filter.status)
                continue;
            out.push_back(a);
        }
        return out;
    }

    std::optional<Assignment> findForUser(long long id, int userId) override
    {
        lastUserIdSeen = userId;
        for (const Assignment& a : assignments)
            if (a.id == id && a.assignedTo == userId)
                return a;
        return std::nullopt;
    }

    void start(long long id, int userId) override
    {
        Assignment* a = find(id);
        if (!a || a->assignedTo != userId)
            throw std::runtime_error("Assignment not found.");
        if (a->status == assignment::kInProgress)
            return;
        if (a->status != assignment::kPending)
            throw std::runtime_error("Only a pending assignment can be started.");
        a->status = assignment::kInProgress;
    }

    CompletionResult complete(long long id, int userId,
                              const std::optional<int>& actual,
                              const std::string& notes,
                              const std::optional<int>& expectedSystem) override
    {
        Assignment* a = find(id);
        if (!a || a->assignedTo != userId)
            throw std::runtime_error("Assignment not found.");
        if (a->status != assignment::kPending &&
            a->status != assignment::kInProgress)
            throw std::runtime_error("This assignment is already closed.");

        CompletionResult result;
        Product& product = products.at(a->productId);
        if (a->type == assignment::kStockCount)
        {
            if (!actual)
                throw std::runtime_error("The counted quantity is required.");
            if (expectedSystem && *expectedSystem != product.quantity)
                throw std::runtime_error("Stock changed.");
            result.previousQuantity = product.quantity;
            const int baseline = a->expectedQuantity.value_or(product.quantity);
            const long long variance =
                static_cast<long long>(*actual) - baseline;
            const long long magnitude = variance < 0 ? -variance : variance;
            const bool requiresApproval =
                magnitude * 100 > static_cast<long long>(baseline) * 10;
            result.newQuantity = requiresApproval ? product.quantity : *actual;
            a->actualQuantity = *actual;
            a->variance = static_cast<int>(variance);
            if (requiresApproval)
                a->approvalStatus = assignment::kApprovalPending;
            else if (*actual != product.quantity)
            {
                product.quantity = *actual;
                result.adjusted = true;
                ++adjustments;
                a->movementId = id;
                a->movementReference = a->countReference;
                a->movementQuantityChange = *actual - result.previousQuantity;
            }
        }
        a->status = assignment::kCompleted;
        a->completionNotes = notes;
        result.assignment = *a;
        return result;
    }

    std::vector<StaffRecord> searchRecords(
        int userId, const StaffRecordFilter& filter) override
    {
        lastUserIdSeen = userId;
        std::vector<StaffRecord> out;
        for (const auto& [id, product] : products)
        {
            const bool assigned = std::any_of(
                assignments.begin(), assignments.end(),
                [&, productId = id](const Assignment& a)
                { return a.productId == productId && a.assignedTo == userId; });
            if (!assigned)
                continue;
            if (!filter.productName.empty() &&
                product.name.find(filter.productName) == std::string::npos)
                continue;
            StaffRecord record;
            record.productId = id;
            record.sku = product.sku;
            record.productName = product.name;
            record.quantity = product.quantity;
            out.push_back(record);
        }
        return out;
    }

    std::optional<StaffRecord> getRecord(int userId, int productId) override
    {
        lastUserIdSeen = userId;
        const auto found = products.find(productId);
        if (found == products.end())
            return std::nullopt;
        StaffRecord record;
        record.productId = productId;
        record.sku = found->second.sku;
        record.productName = found->second.name;
        record.quantity = found->second.quantity;
        for (const Assignment& a : assignments)
            if (a.productId == productId && a.assignedTo == userId)
                record.assignments.push_back(a);
        if (record.assignments.empty())
            return std::nullopt;
        return record;
    }

    std::vector<ReportOption> recordCategories(int) override { return {}; }

    AssignmentCounts counts(int userId) override
    {
        AssignmentCounts counts;
        for (const Assignment& a : assignments)
        {
            if (a.assignedTo != userId || a.status == assignment::kCancelled)
                continue;
            ++counts.total;
            if (a.status == assignment::kPending) ++counts.pending;
            if (a.status == assignment::kInProgress) ++counts.inProgress;
            if (a.status == assignment::kCompleted) ++counts.completed;
        }
        return counts;
    }

    std::vector<StaffNotification> notifications(int) override { return {}; }

    ReportPage report(int userId, StaffReportType, const ReportFilter& filter,
                      int page, int pageSize) override
    {
        lastUserIdSeen = userId;
        lastReportFilter = filter;
        ReportPage out;
        out.page = page;
        out.pageSize = pageSize;
        return out;
    }

    ReportFilter lastReportFilter;
};
