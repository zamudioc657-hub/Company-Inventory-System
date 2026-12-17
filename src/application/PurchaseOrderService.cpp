#include "application/PurchaseOrderService.h"

#include "application/BatchValidation.h"
#include <set>
#include <utility>

#include "application/ServiceErrors.h"

namespace
{
    constexpr size_t kMaxItems = 100;
    constexpr size_t kMaxNotes = 500;

    std::string trim(const std::string& value)
    {
        constexpr const char* whitespace = " \t\r\n";
        const size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    void requirePositiveId(int id, const char* label)
    {
        if (id <= 0)
            throw ValidationError(std::string(label) +
                                  " must be greater than zero.");
    }
}

PurchaseOrderService::PurchaseOrderService(
    IPurchaseOrderRepository& repository)
    : m_repository(repository)
{
}

PurchaseOrder PurchaseOrderService::createOrder(
    int supplierId, int userId, std::vector<PurchaseOrderItem> items,
    std::string notes)
{
    requirePositiveId(supplierId, "Supplier id");
    requirePositiveId(userId, "User id");
    if (items.empty() || items.size() > kMaxItems)
        throw ValidationError("A purchase order must contain 1 to 100 items.");

    std::set<int> products;
    for (const PurchaseOrderItem& item : items)
    {
        requirePositiveId(item.productId, "Product id");
        if (item.requestedQuantity <= 0)
            throw ValidationError("Requested quantities must be positive.");
        if (!products.insert(item.productId).second)
            throw ValidationError(
                "A product can only appear once on a purchase order.");
    }

    notes = trim(notes);
    if (notes.size() > kMaxNotes)
        throw ValidationError("Notes must be at most 500 characters.");

    PurchaseOrder order;
    order.supplierId = supplierId;
    order.createdBy = userId;
    order.status = PurchaseOrderStatus::Pending;
    order.items = std::move(items);
    order.notes = std::move(notes);
    return m_repository.create(order);
}

std::vector<PurchaseOrder> PurchaseOrderService::listOrders()
{
    return m_repository.getAll();
}

PurchaseOrder PurchaseOrderService::getOrder(int id)
{
    requirePositiveId(id, "Purchase order id");
    const auto order = m_repository.getById(id);
    if (!order)
        throw NotFoundError("Purchase order not found.");
    return *order;
}

PurchaseOrder PurchaseOrderService::approveOrder(int id, int userId)
{
    requirePositiveId(id, "Purchase order id");
    requirePositiveId(userId, "User id");
    return m_repository.approve(id, userId);
}

PurchaseOrder PurchaseOrderService::receiveOrder(
    int id, int userId, std::map<int, StockBatchDetails> batches)
{
    requirePositiveId(id, "Purchase order id");
    requirePositiveId(userId, "User id");
    for (auto& [productId, batch] : batches)
    {
        requirePositiveId(productId, "Product id");
        batch_validation::normalizeAndValidate(batch);
    }
    return m_repository.receive(id, userId, batches);
}

PurchaseOrder PurchaseOrderService::cancelOrder(
    int id, int userId, std::string note)
{
    requirePositiveId(id, "Purchase order id");
    requirePositiveId(userId, "User id");
    note = trim(note);
    if (note.size() > kMaxNotes)
        throw ValidationError("Cancellation note must be at most 500 characters.");
    return m_repository.cancel(id, userId, note);
}
