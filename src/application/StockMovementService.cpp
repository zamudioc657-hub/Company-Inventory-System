#include "application/StockMovementService.h"

#include "application/BatchValidation.h"
#include "application/ServiceErrors.h"

namespace
{
    constexpr size_t kMaxReference = 100;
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
}

StockMovementService::StockMovementService(
    IStockMovementRepository& repository)
    : m_repository(repository)
{
}

StockMovement StockMovementService::recordMovement(
    int productId, MovementType type, int quantity,
    std::string referenceNumber, std::string notes,
    StockBatchDetails batch, std::optional<int> expectedQuantity,
    std::optional<AmmunitionIssuance> issuance)
{
    if (issuance)
    {
        if (type != MovementType::StockOut)
            throw ValidationError(
                "An ammunition issuance requires a stock out movement.");
        if (issuance->type != "CUSTOMER" &&
            issuance->type != "RANGE_CONSUMPTION")
            throw ValidationError(
                "Issuance type must be CUSTOMER or RANGE_CONSUMPTION.");
        if (issuance->issuedBy <= 0)
            throw ValidationError("An issuing employee is required.");
        if (issuance->type == "CUSTOMER" &&
            (!issuance->customerId || *issuance->customerId <= 0))
            throw ValidationError("A customer is required for a customer issuance.");
        if (issuance->customerId && *issuance->customerId <= 0)
            throw ValidationError("Customer id must be greater than zero.");
        if (issuance->transactionId && *issuance->transactionId <= 0)
            throw ValidationError("Transaction id must be greater than zero.");
    }

    if (productId <= 0)
        throw ValidationError("Product id must be greater than zero.");
    if (type != MovementType::StockIn && type != MovementType::StockOut &&
        type != MovementType::Adjustment)
        throw ValidationError("Movement type is invalid.");
    if (quantity < 0)
        throw ValidationError("Quantity cannot be negative.");
    if ((type == MovementType::StockIn || type == MovementType::StockOut) &&
        quantity == 0)
        throw ValidationError("Quantity must be greater than zero.");

    referenceNumber = trim(referenceNumber);
    notes = trim(notes);
    if (referenceNumber.size() > kMaxReference)
        throw ValidationError(
            "Reference number must be at most 100 characters.");
    if (notes.size() > kMaxNotes)
        throw ValidationError("Notes must be at most 500 characters.");

    const bool batchProvided =
        !batch.batchNumber.empty() || !batch.manufacturingDate.empty() ||
        !batch.expirationDate.empty() || !batch.supplierReference.empty();
    if (batchProvided && type != MovementType::StockIn)
        throw ValidationError("Batch details can only be supplied for stock in.");
    if (batchProvided)
        batch_validation::normalizeAndValidate(batch);

    return m_repository.recordMovement(
        productId, type, quantity, referenceNumber, notes, batch,
        expectedQuantity, issuance);
}

std::vector<StockMovement> StockMovementService::listByProduct(int productId)
{
    if (productId <= 0)
        throw ValidationError("Product id must be greater than zero.");
    return m_repository.getByProduct(productId);
}

std::vector<StockMovement> StockMovementService::listRecent()
{
    return m_repository.getRecent();
}

std::vector<InventoryBatch> StockMovementService::listBatches(int productId)
{
    if (productId < 0)
        throw ValidationError("Product id cannot be negative.");
    return m_repository.getBatches(productId);
}
