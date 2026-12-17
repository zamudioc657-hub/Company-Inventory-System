#include "application/FirearmService.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <string_view>

#include "application/ServiceErrors.h"

namespace
{
    std::string trim(std::string value)
    {
        constexpr std::string_view whitespace = " \t\r\n";
        const std::size_t first = value.find_first_not_of(whitespace);
        if (first == std::string::npos)
            return {};
        const std::size_t last = value.find_last_not_of(whitespace);
        return value.substr(first, last - first + 1);
    }

    bool validCalendarDate(const std::string& value)
    {
        if (value.size() != 10 || value[4] != '-' || value[7] != '-')
            return false;
        for (std::size_t i = 0; i < value.size(); ++i)
            if (i != 4 && i != 7 &&
                !std::isdigit(static_cast<unsigned char>(value[i])))
                return false;

        const int year = std::stoi(value.substr(0, 4));
        const int month = std::stoi(value.substr(5, 2));
        const int day = std::stoi(value.substr(8, 2));
        if (year < 1 || month < 1 || month > 12)
            return false;
        constexpr int daysPerMonth[] =
            {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        int maxDay = daysPerMonth[month - 1];
        const bool leap = year % 4 == 0 &&
                          (year % 100 != 0 || year % 400 == 0);
        if (month == 2 && leap)
            maxDay = 29;
        return day >= 1 && day <= maxDay;
    }

    void requireLength(const std::string& value, std::size_t maximum,
                       const char* label)
    {
        if (value.size() > maximum)
            throw ValidationError(std::string(label) + " is too long.");
    }

    void requireId(long long id)
    {
        if (id <= 0)
            throw ValidationError("Firearm id must be greater than zero.");
    }

    std::string todayIso()
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        char buffer[16];
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
        return buffer;
    }

    bool isClosed(const Firearm& firearm)
    {
        return firearm.status == "DISPOSED" || firearm.status == "TRANSFERRED";
    }

    bool maintenanceOpen(const Firearm& firearm)
    {
        return firearm.maintenanceStatus == "PENDING" ||
               firearm.maintenanceStatus == "IN_PROGRESS";
    }
}

FirearmService::FirearmService(IFirearmRepository& repository)
    : m_repository(repository)
{
}

void FirearmService::validateActor(int actorUserId)
{
    if (actorUserId <= 0)
        throw ValidationError("A valid authenticated user is required.");
}

void FirearmService::validateDate(const std::string& date, const char* label)
{
    if (!validCalendarDate(date))
        throw ValidationError(std::string(label) +
                              " must be a valid date in YYYY-MM-DD format.");
}

void FirearmService::validateNotes(const std::string& notes)
{
    if (notes.size() > 2000)
        throw ValidationError("Notes must be at most 2000 characters.");
}

void FirearmService::validate(Firearm& firearm)
{
    firearm.assetId = trim(firearm.assetId);
    firearm.manufacturer = trim(firearm.manufacturer);
    firearm.model = trim(firearm.model);
    firearm.serialNumber = trim(firearm.serialNumber);
    firearm.caliber = trim(firearm.caliber);
    firearm.acquisitionDate = trim(firearm.acquisitionDate);
    firearm.acquisitionSource = trim(firearm.acquisitionSource);
    firearm.ownership = trim(firearm.ownership);
    firearm.registrationReference = trim(firearm.registrationReference);
    firearm.currentCustodian = trim(firearm.currentCustodian);
    firearm.storageLocation = trim(firearm.storageLocation);

    if (firearm.assetId.empty() || firearm.manufacturer.empty() ||
        firearm.model.empty() || firearm.serialNumber.empty() ||
        firearm.caliber.empty() || firearm.acquisitionSource.empty() ||
        firearm.ownership.empty() || firearm.storageLocation.empty())
        throw ValidationError(
            "Asset ID, manufacturer, model, serial number, caliber, "
            "acquisition source, ownership, and storage location are required.");

    requireLength(firearm.assetId, 50, "Asset ID");
    requireLength(firearm.manufacturer, 150, "Manufacturer");
    requireLength(firearm.model, 150, "Model");
    requireLength(firearm.serialNumber, 100, "Serial number");
    requireLength(firearm.caliber, 50, "Caliber");
    requireLength(firearm.acquisitionSource, 200, "Acquisition source");
    requireLength(firearm.ownership, 200, "Ownership");
    requireLength(firearm.registrationReference, 255,
                  "Registration reference");
    requireLength(firearm.currentCustodian, 150, "Current custodian");
    requireLength(firearm.storageLocation, 150, "Storage location");
    validateDate(firearm.acquisitionDate, "Acquisition date");

    if (firearm.status != "ACTIVE" && firearm.status != "LOST")
        throw ValidationError("Initial firearm status must be ACTIVE or LOST.");
    if (firearm.custodyStatus != "IN_STORAGE" &&
        firearm.custodyStatus != "ISSUED" &&
        firearm.custodyStatus != "IN_REPAIR" &&
        firearm.custodyStatus != "IN_TRANSIT")
        throw ValidationError("Firearm custody status is invalid.");
}

std::vector<Firearm> FirearmService::listFirearms()
{
    return m_repository.getAll();
}

Firearm FirearmService::getFirearm(long long id)
{
    requireId(id);
    return m_repository.getById(id);
}

Firearm FirearmService::createFirearm(Firearm firearm, int actorUserId)
{
    validateActor(actorUserId);
    firearm.id = 0;
    validate(firearm);
    const long long id = m_repository.create(firearm, actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::updateFirearm(Firearm firearm, int actorUserId)
{
    validateActor(actorUserId);
    requireId(firearm.id);
    const Firearm existing = m_repository.getById(firearm.id);
    if (existing.status == "DISPOSED" || existing.status == "TRANSFERRED")
        throw ValidationError("Closed firearm records cannot be edited.");
    firearm.status = existing.status;
    firearm.custodyStatus = existing.custodyStatus;
    firearm.currentCustodian = existing.currentCustodian;
    firearm.storageLocation = existing.storageLocation;
    validate(firearm);
    if (firearm.ownership != existing.ownership)
        throw ValidationError(
            "Use the firearm transfer action to change ownership.");
    m_repository.update(firearm, actorUserId);
    return m_repository.getById(firearm.id);
}

Firearm FirearmService::recordCustody(
    long long id, std::string custodyStatus, std::string custodian,
    std::string location, std::string notes, int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    custodyStatus = trim(std::move(custodyStatus));
    custodian = trim(std::move(custodian));
    location = trim(std::move(location));
    notes = trim(std::move(notes));
    validateNotes(notes);
    if (custodyStatus != "IN_STORAGE" && custodyStatus != "ISSUED" &&
        custodyStatus != "IN_REPAIR" && custodyStatus != "IN_TRANSIT")
        throw ValidationError("Firearm custody status is invalid.");
    if (location.empty())
        throw ValidationError("Storage location is required.");
    requireLength(custodian, 150, "Current custodian");
    requireLength(location, 150, "Storage location");
    const Firearm firearm = m_repository.getById(id);
    if (firearm.status != "ACTIVE" && firearm.status != "OUT_OF_SERVICE")
        throw ValidationError(
            "Custody cannot be changed for a lost, disposed, or transferred firearm.");
    if (firearm.custodyStatus == "ISSUED" || custodyStatus == "ISSUED")
        throw ValidationError(
            "Use the firearm issuance or return workflow "
            "to change issued custody.");
    m_repository.recordCustody(id, custodyStatus, custodian, location, notes,
                               actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::recordStatus(long long id, std::string status,
                                     std::string notes, int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    status = trim(std::move(status));
    notes = trim(std::move(notes));
    validateNotes(notes);
    if (status != "ACTIVE" && status != "LOST" && status != "OUT_OF_SERVICE")
        throw ValidationError(
            "Use the dedicated transfer or disposal action to close a firearm record.");
    const Firearm firearm = m_repository.getById(id);
    if (isClosed(firearm))
        throw ValidationError("Closed firearm records cannot change status.");
    if (firearm.status == status)
        throw ValidationError("The firearm already has that status.");
    if (status == "OUT_OF_SERVICE" && notes.empty())
        throw ValidationError(
            "Notes explaining why the firearm is out of service are required.");
    if (status == "ACTIVE")
    {
        if (firearm.status == "OUT_OF_SERVICE")
            throw ValidationError(
                "An out-of-service firearm can only return to service "
                "through the clearance action.");
        // A recovered firearm that was withheld for inspection or repair
        // must not skip its clearance by being marked ACTIVE.
        if (!firearm.clearedForService)
            status = "OUT_OF_SERVICE";
    }
    m_repository.recordStatus(id, status, notes, actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::recordInspection(
    long long id, std::string date, std::string result,
    std::string nextDueDate, std::string reference, std::string notes,
    int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    date = trim(std::move(date));
    result = trim(std::move(result));
    nextDueDate = trim(std::move(nextDueDate));
    reference = trim(std::move(reference));
    notes = trim(std::move(notes));
    validateDate(date, "Inspection date");
    validateNotes(notes);
    requireLength(reference, 100, "Inspection reference");
    if (result != "PASS" && result != "FAIL" && result != "NEEDS_MAINTENANCE")
        throw ValidationError(
            "Inspection result must be PASS, FAIL, or NEEDS_MAINTENANCE.");
    if (!nextDueDate.empty())
    {
        validateDate(nextDueDate, "Next inspection due date");
        if (nextDueDate < date)
            throw ValidationError(
                "The next inspection due date cannot be before the "
                "inspection date.");
    }
    if (notes.empty())
        throw ValidationError("Inspection notes are required.");
    const Firearm firearm = m_repository.getById(id);
    if (isClosed(firearm))
        throw ValidationError("Closed firearm records cannot be inspected.");
    m_repository.recordInspection(id, date, result, nextDueDate, reference,
                                  notes, actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::recordMaintenance(
    long long id, std::string date, std::string maintenanceStatus,
    std::string reference, std::string notes, int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    date = trim(std::move(date));
    maintenanceStatus = trim(std::move(maintenanceStatus));
    reference = trim(std::move(reference));
    notes = trim(std::move(notes));
    validateDate(date, "Maintenance date");
    validateNotes(notes);
    requireLength(reference, 100, "Maintenance reference");
    if (maintenanceStatus != "PENDING" && maintenanceStatus != "IN_PROGRESS" &&
        maintenanceStatus != "COMPLETED")
        throw ValidationError(
            "Maintenance status must be PENDING, IN_PROGRESS, or COMPLETED.");
    if (notes.empty())
        throw ValidationError("Maintenance notes are required.");
    const Firearm firearm = m_repository.getById(id);
    if (isClosed(firearm))
        throw ValidationError("Closed firearm records cannot be maintained.");
    m_repository.recordMaintenance(id, date, maintenanceStatus, reference,
                                   notes, actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::clearForService(long long id, std::string notes,
                                        int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    notes = trim(std::move(notes));
    validateNotes(notes);
    if (notes.empty())
        throw ValidationError("Clearance notes are required.");
    const Firearm firearm = m_repository.getById(id);
    if (firearm.status != "OUT_OF_SERVICE")
        throw ValidationError(
            "Only an out-of-service firearm can be cleared for service.");
    if (maintenanceOpen(firearm))
        throw ValidationError(
            "Maintenance must be completed before the firearm can be cleared.");
    if (firearm.reinspectionRequired)
        throw ValidationError(
            "A passing inspection must be recorded before the firearm can be "
            "cleared.");
    m_repository.clearForService(id, notes, actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::transfer(long long id, std::string newOwner,
                                 std::string registrationReference,
                                 std::string notes, int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    newOwner = trim(std::move(newOwner));
    registrationReference = trim(std::move(registrationReference));
    notes = trim(std::move(notes));
    validateNotes(notes);
    if (newOwner.empty())
        throw ValidationError("New owner is required for a transfer.");
    if (notes.empty())
        throw ValidationError("Transfer notes are required.");
    requireLength(newOwner, 200, "New owner");
    requireLength(registrationReference, 255, "Registration reference");
    const Firearm firearm = m_repository.getById(id);
    if (firearm.status != "ACTIVE")
        throw ValidationError("Only active firearms can be transferred.");
    if (firearm.custodyStatus == "ISSUED")
        throw ValidationError(
            "An issued firearm cannot be transferred or disposed. "
            "Record its return first.");
    m_repository.transfer(id, newOwner, registrationReference, notes,
                          actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::dispose(long long id, std::string reference,
                                std::string notes, int actorUserId)
{
    validateActor(actorUserId);
    requireId(id);
    reference = trim(std::move(reference));
    notes = trim(std::move(notes));
    validateNotes(notes);
    requireLength(reference, 100, "Disposal reference");
    if (notes.empty())
        throw ValidationError("Disposal notes are required.");
    const Firearm firearm = m_repository.getById(id);
    if (firearm.status != "ACTIVE" && firearm.status != "OUT_OF_SERVICE")
        throw ValidationError(
            "Only active or out-of-service firearms can be disposed.");
    if (firearm.custodyStatus == "ISSUED")
        throw ValidationError(
            "An issued firearm cannot be transferred or disposed. "
            "Record its return first.");
    m_repository.dispose(id, reference, notes, actorUserId);
    return m_repository.getById(id);
}

Firearm FirearmService::issueFirearm(long long firearmId, std::string issuedTo,
                                     std::string location, std::string remarks,
                                     int actorUserId)
{
    validateActor(actorUserId);
    requireId(firearmId);
    issuedTo = trim(std::move(issuedTo));
    location = trim(std::move(location));
    remarks = trim(std::move(remarks));
    validateNotes(remarks);
    if (issuedTo.empty())
        throw ValidationError("Issued recipient is required.");
    if (location.empty())
        throw ValidationError("Storage location is required.");
    requireLength(issuedTo, 150, "Issued recipient");
    requireLength(location, 150, "Storage location");
    const Firearm firearm = m_repository.getById(firearmId);
    // Operational safety gate: an out-of-service firearm is never issued
    // until an authorized user has recorded its clearance.
    if (firearm.status == "OUT_OF_SERVICE" || !firearm.clearedForService)
        throw ValidationError(
            "This firearm is out of service and cannot be issued until an "
            "authorized user records its clearance.");
    if (firearm.status != "ACTIVE")
        throw ValidationError("Only active firearms can be issued.");
    if (firearm.custodyStatus != "IN_STORAGE")
        throw ValidationError("Only firearms in storage can be issued.");
    if (!firearm.nextInspectionDue.empty() &&
        firearm.nextInspectionDue < todayIso())
        throw ValidationError(
            "The scheduled inspection for this firearm is overdue. "
            "Record a passing inspection before issuing.");
    m_repository.issueFirearm(firearmId, issuedTo, location, remarks,
                               actorUserId);
    return m_repository.getById(firearmId);
}

Firearm FirearmService::returnFirearm(long long issueId,
                                      std::string returnCondition,
                                      std::string remarks, std::string location,
                                      int actorUserId)
{
    validateActor(actorUserId);
    requireId(issueId);
    returnCondition = trim(std::move(returnCondition));
    remarks = trim(std::move(remarks));
    location = trim(std::move(location));
    validateNotes(remarks);
    if (returnCondition != "GOOD" && returnCondition != "DAMAGED" &&
        returnCondition != "NEEDS_INSPECTION")
        throw ValidationError("Return condition is invalid.");
    if (location.empty())
        throw ValidationError("Return location is required.");
    requireLength(location, 150, "Return location");
    const long long firearmId =
        m_repository.returnFirearm(issueId, returnCondition, remarks, location, actorUserId);

    return m_repository.getById(firearmId);
}
