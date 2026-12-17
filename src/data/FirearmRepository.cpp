#include "data/FirearmRepository.h"

#include <mariadb/conncpp.hpp>

#include <memory>
#include <string>
#include <type_traits>

#include "application/ServiceErrors.h"

namespace
{
    constexpr const char* kSelectFirearm =
        "SELECT firearm_id, asset_id, manufacturer, firearm_model, "
        "serial_number, caliber, DATE_FORMAT(acquisition_date, '%Y-%m-%d'), "
        "acquisition_source, ownership_info, registration_reference, "
        "asset_status, custody_status, current_custodian, storage_location, "
        "DATE_FORMAT(created_at, '%Y-%m-%d %H:%i:%s'), "
        "DATE_FORMAT(updated_at, '%Y-%m-%d %H:%i:%s'), "
        "DATE_FORMAT(last_inspection_date, '%Y-%m-%d'), "
        "DATE_FORMAT(next_inspection_due, '%Y-%m-%d'), "
        "last_inspection_result, "
        "(SELECT iu.full_name FROM users iu "
        " WHERE iu.user_id = firearms.last_inspected_by), "
        "maintenance_status, "
        "DATE_FORMAT(maintenance_completed_date, '%Y-%m-%d'), "
        "cleared_for_service, reinspection_required, "
        "(SELECT cu.full_name FROM users cu "
        " WHERE cu.user_id = firearms.cleared_by), "
        "DATE_FORMAT(cleared_at, '%Y-%m-%d %H:%i:%s') "
        "FROM firearms ";

    std::string text(sql::ResultSet& result, int column)
    {
        const sql::SQLString value = result.getString(column);
        return result.wasNull() ? std::string() : std::string(value.c_str());
    }

    Firearm readFirearm(sql::ResultSet& result)
    {
        Firearm firearm;
        firearm.id = result.getInt64(1);
        firearm.assetId = text(result, 2);
        firearm.manufacturer = text(result, 3);
        firearm.model = text(result, 4);
        firearm.serialNumber = text(result, 5);
        firearm.caliber = text(result, 6);
        firearm.acquisitionDate = text(result, 7);
        firearm.acquisitionSource = text(result, 8);
        firearm.ownership = text(result, 9);
        firearm.registrationReference = text(result, 10);
        firearm.status = text(result, 11);
        firearm.custodyStatus = text(result, 12);
        firearm.currentCustodian = text(result, 13);
        firearm.storageLocation = text(result, 14);
        firearm.createdAt = text(result, 15);
        firearm.updatedAt = text(result, 16);
        firearm.lastInspectionDate = text(result, 17);
        firearm.nextInspectionDue = text(result, 18);
        firearm.lastInspectionResult = text(result, 19);
        firearm.lastInspectedBy = text(result, 20);
        firearm.maintenanceStatus = text(result, 21);
        firearm.maintenanceCompletedDate = text(result, 22);
        firearm.clearedForService = result.getInt(23) != 0;
        firearm.reinspectionRequired = result.getInt(24) != 0;
        firearm.clearedBy = text(result, 25);
        firearm.clearedAt = text(result, 26);
        return firearm;
    }

    void loadIssues(sql::Connection& connection, Firearm& firearm)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT fi.firearm_issue_id, fi.firearm_id, fi.issued_to, "
                "iu.full_name, "
                "DATE_FORMAT(fi.issued_at, '%Y-%m-%d %H:%i:%s'), "
                "DATE_FORMAT(fi.returned_at, '%Y-%m-%d %H:%i:%s'), "
                "ru.full_name, fi.return_condition, fi.issue_remarks, "
                "fi.return_remarks "
                "FROM firearm_issues fi "
                "JOIN users iu ON iu.user_id = fi.issued_by "
                "LEFT JOIN users ru ON ru.user_id = fi.received_by "
                "WHERE fi.firearm_id = ? "
                "ORDER BY fi.issued_at DESC, fi.firearm_issue_id DESC"));
        statement->setInt64(1, firearm.id);
        std::unique_ptr<sql::ResultSet> results(statement->executeQuery());
        while (results->next())
        {
            FirearmIssue issue;
            issue.id = results->getInt64(1);
            issue.firearmId = results->getInt64(2);
            issue.issuedTo = text(*results, 3);
            issue.issuedBy = text(*results, 4);
            issue.issuedAt = text(*results, 5);
            issue.returnedAt = text(*results, 6);
            issue.receivedBy = text(*results, 7);
            issue.returnCondition = text(*results, 8);
            issue.issueRemarks = text(*results, 9);
            issue.returnRemarks = text(*results, 10);
            firearm.issues.push_back(std::move(issue));
        }
    }

    void loadEvents(sql::Connection& connection, Firearm& firearm)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "SELECT e.firearm_event_id, e.event_type, e.previous_value, "
                "e.new_value, e.event_reference, e.details, u.full_name, "
                "DATE_FORMAT(e.occurred_at, '%Y-%m-%d %H:%i:%s') "
                "FROM firearm_events e JOIN users u "
                "ON u.user_id = e.performed_by "
                "WHERE e.firearm_id = ? "
                "ORDER BY e.occurred_at DESC, e.firearm_event_id DESC"));
        statement->setInt64(1, firearm.id);
        std::unique_ptr<sql::ResultSet> results(statement->executeQuery());
        while (results->next())
        {
            FirearmEvent event;
            event.id = results->getInt64(1);
            event.type = text(*results, 2);
            event.previousValue = text(*results, 3);
            event.newValue = text(*results, 4);
            event.reference = text(*results, 5);
            event.details = text(*results, 6);
            event.performedBy = text(*results, 7);
            event.occurredAt = text(*results, 8);
            firearm.events.push_back(std::move(event));
        }
    }

    void appendEvent(sql::Connection& connection, long long firearmId,
                     const std::string& type, const std::string& previousValue,
                     const std::string& newValue, const std::string& reference,
                     const std::string& details, int actorUserId)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                "INSERT INTO firearm_events "
                "(firearm_id, event_type, previous_value, new_value, "
                "event_reference, details, performed_by) "
                "VALUES (?, ?, ?, ?, ?, ?, ?)"));
        statement->setInt64(1, firearmId);
        statement->setString(2, type);
        statement->setString(3, previousValue);
        statement->setString(4, newValue);
        statement->setString(5, reference);
        statement->setString(6, details);
        statement->setInt(7, actorUserId);
        statement->executeUpdate();
    }

    [[noreturn]] void translate(sql::SQLException& error)
    {
        if (error.getErrorCode() == 1062)
            throw ConstraintViolation(
                "A firearm with that asset ID or serial number already exists.");
        if (error.getErrorCode() == 1451 || error.getErrorCode() == 1452)
            throw ConstraintViolation(
                "The firearm or responsible user could not be found.");
        throw DatabaseError(std::string("Database error: ") + error.what());
    }

    template <class F>
    auto guarded(F&& operation) -> decltype(operation())
    {
        try
        {
            return operation();
        }
        catch (sql::SQLException& error)
        {
            translate(error);
        }
    }

    template <class F>
    auto transaction(sql::Connection& connection, F&& operation)
        -> decltype(operation())
    {
        connection.setAutoCommit(false);
        try
        {
            if constexpr (std::is_void_v<decltype(operation())>)
            {
                operation();
                connection.commit();
                connection.setAutoCommit(true);
            }
            else
            {
                auto result = operation();
                connection.commit();
                connection.setAutoCommit(true);
                return result;
            }
        }
        catch (...)
        {
            connection.rollback();
            connection.setAutoCommit(true);
            throw;
        }
    }

    long long lastInsertId(sql::Connection& connection)
    {
        std::unique_ptr<sql::Statement> statement(connection.createStatement());
        std::unique_ptr<sql::ResultSet> result(
            statement->executeQuery("SELECT LAST_INSERT_ID()"));
        if (!result->next())
            throw DatabaseError("Could not read the new firearm id.");
        return result->getInt64(1);
    }

    Firearm fetchFirearm(sql::Connection& connection, long long id,
                         bool forUpdate = false)
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            connection.prepareStatement(
                std::string(kSelectFirearm) + "WHERE firearm_id = ?" +
                (forUpdate ? " FOR UPDATE" : "")));
        statement->setInt64(1, id);
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery());
        if (!result->next())
            throw NotFoundError("Firearm not found.");
        return readFirearm(*result);
    }

    std::string custodyLabel(const Firearm& firearm)
    {
        return firearm.custodyStatus + "; custodian=" +
               firearm.currentCustodian + "; location=" +
               firearm.storageLocation;
    }

    std::string registrySnapshot(const Firearm& firearm)
    {
        return "asset=" + firearm.assetId +
               "; manufacturer=" + firearm.manufacturer +
               "; model=" + firearm.model +
               "; serial=" + firearm.serialNumber +
               "; caliber=" + firearm.caliber +
               "; acquired=" + firearm.acquisitionDate +
               "; source=" + firearm.acquisitionSource +
               "; owner=" + firearm.ownership +
               "; registration=" + firearm.registrationReference;
    }
}

FirearmRepository::FirearmRepository(DatabaseConnection& db) : m_db(db) {}

std::vector<Firearm> FirearmRepository::getAll()
{
    return guarded([&]
    {
        std::unique_ptr<sql::PreparedStatement> statement(
            m_db.get().prepareStatement(
                std::string(kSelectFirearm) +
                "ORDER BY asset_status, asset_id, firearm_id"));
        std::unique_ptr<sql::ResultSet> results(statement->executeQuery());
        std::vector<Firearm> firearms;
        while (results->next())
            firearms.push_back(readFirearm(*results));
        return firearms;
    });
}

Firearm FirearmRepository::getById(long long id)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        Firearm firearm = fetchFirearm(connection, id);
        loadEvents(connection, firearm);
        loadIssues(connection, firearm);
        return firearm;
    });
}

long long FirearmRepository::create(const Firearm& firearm, int actorUserId)
{
    return guarded([&]
    {
        sql::Connection& connection = m_db.get();
        return transaction(connection, [&]
        {
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "INSERT INTO firearms "
                    "(asset_id, manufacturer, firearm_model, serial_number, "
                    "caliber, acquisition_date, acquisition_source, "
                    "ownership_info, registration_reference, asset_status, "
                    "custody_status, current_custodian, storage_location, "
                    "created_by, updated_by) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
            statement->setString(1, firearm.assetId);
            statement->setString(2, firearm.manufacturer);
            statement->setString(3, firearm.model);
            statement->setString(4, firearm.serialNumber);
            statement->setString(5, firearm.caliber);
            statement->setString(6, firearm.acquisitionDate);
            statement->setString(7, firearm.acquisitionSource);
            statement->setString(8, firearm.ownership);
            statement->setString(9, firearm.registrationReference);
            statement->setString(10, firearm.status);
            statement->setString(11, firearm.custodyStatus);
            statement->setString(12, firearm.currentCustodian);
            statement->setString(13, firearm.storageLocation);
            statement->setInt(14, actorUserId);
            statement->setInt(15, actorUserId);
            statement->executeUpdate();

            const long long id = lastInsertId(connection);
            appendEvent(connection, id, "REGISTERED", "",
                        firearm.assetId + " (" + firearm.serialNumber + ")",
                        "", "Firearm registered.", actorUserId);
            return id;
        });
    });
}

void FirearmRepository::update(const Firearm& firearm, int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, firearm.id, true);
            if (previous.status == "DISPOSED" ||
                previous.status == "TRANSFERRED")
                throw ConstraintViolation("Closed firearm records cannot be edited.");

            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET asset_id = ?, manufacturer = ?, "
                    "firearm_model = ?, serial_number = ?, caliber = ?, "
                    "acquisition_date = ?, acquisition_source = ?, "
                    "ownership_info = ?, registration_reference = ?, "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setString(1, firearm.assetId);
            statement->setString(2, firearm.manufacturer);
            statement->setString(3, firearm.model);
            statement->setString(4, firearm.serialNumber);
            statement->setString(5, firearm.caliber);
            statement->setString(6, firearm.acquisitionDate);
            statement->setString(7, firearm.acquisitionSource);
            statement->setString(8, firearm.ownership);
            statement->setString(9, firearm.registrationReference);
            statement->setInt(10, actorUserId);
            statement->setInt64(11, firearm.id);
            statement->executeUpdate();

            if (registrySnapshot(previous) != registrySnapshot(firearm))
                appendEvent(connection, firearm.id, "DETAILS_UPDATED",
                            registrySnapshot(previous),
                            registrySnapshot(firearm), "",
                            "Registry details updated.", actorUserId);
        });
    });
}

void FirearmRepository::recordCustody(
    long long id, const std::string& custodyStatus,
    const std::string& custodian, const std::string& location,
    const std::string& notes, int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, id, true);
            if (previous.status != "ACTIVE" &&
                previous.status != "OUT_OF_SERVICE")
                throw ConstraintViolation(
                    "Only active or out-of-service firearms can change custody.");
            if (previous.custodyStatus == "ISSUED" || custodyStatus == "ISSUED")
                throw ConstraintViolation(
                    "Use the firearm issuance or return workflow "
                    "to change issued custody.");
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET custody_status = ?, "
                    "current_custodian = ?, storage_location = ?, "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setString(1, custodyStatus);
            statement->setString(2, custodian);
            statement->setString(3, location);
            statement->setInt(4, actorUserId);
            statement->setInt64(5, id);
            statement->executeUpdate();
            Firearm next = previous;
            next.custodyStatus = custodyStatus;
            next.currentCustodian = custodian;
            next.storageLocation = location;
            appendEvent(connection, id, "CUSTODY_CHANGED",
                        custodyLabel(previous), custodyLabel(next), "", notes,
                        actorUserId);
        });
    });
}

void FirearmRepository::recordStatus(long long id, const std::string& status,
                                     const std::string& notes, int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, id, true);
            if (previous.status == "DISPOSED" ||
                previous.status == "TRANSFERRED")
                throw ConstraintViolation("Closed firearm records cannot change status.");
            if (status == "ACTIVE" &&
                (previous.status == "OUT_OF_SERVICE" ||
                 !previous.clearedForService))
                throw ConstraintViolation(
                    "An out-of-service firearm can only return to service "
                    "through a recorded clearance.");
            // Leaving service always demands a fresh passing inspection
            // before a clearance can be recorded.
            const bool leavingService = status == "OUT_OF_SERVICE";
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET asset_status = ?, "
                    "cleared_for_service = IF(?, 0, cleared_for_service), "
                    "reinspection_required = "
                    "IF(?, 1, reinspection_required), "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setString(1, status);
            statement->setBoolean(2, leavingService);
            statement->setBoolean(3, leavingService);
            statement->setInt(4, actorUserId);
            statement->setInt64(5, id);
            statement->executeUpdate();
            appendEvent(connection, id, "STATUS_CHANGED", previous.status,
                        status, "", notes, actorUserId);
        });
    });
}

void FirearmRepository::recordInspection(
    long long id, const std::string& date, const std::string& result,
    const std::string& nextDueDate, const std::string& reference,
    const std::string& notes, int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm firearm = fetchFirearm(connection, id, true);
            if (firearm.status == "DISPOSED" ||
                firearm.status == "TRANSFERRED")
                throw ConstraintViolation("Closed firearm records cannot be inspected.");

            const bool passed = result == "PASS";
            const bool takeOutOfService = !passed && firearm.status == "ACTIVE";
            // A failed inspection that needs repair opens a maintenance job
            // unless one is already being worked.
            const bool openMaintenance =
                !passed && (firearm.maintenanceStatus == "NONE" ||
                            firearm.maintenanceStatus == "COMPLETED");

            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET "
                    "last_inspection_date = ?, "
                    "next_inspection_due = NULLIF(?, ''), "
                    "last_inspection_result = ?, last_inspected_by = ?, "
                    "asset_status = IF(?, 'OUT_OF_SERVICE', asset_status), "
                    "cleared_for_service = IF(?, cleared_for_service, 0), "
                    "reinspection_required = ?, "
                    "maintenance_status = IF(?, 'PENDING', maintenance_status), "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setString(1, date);
            statement->setString(2, nextDueDate);
            statement->setString(3, result);
            statement->setInt(4, actorUserId);
            statement->setBoolean(5, takeOutOfService);
            statement->setBoolean(6, passed);
            // A pass satisfies the re-inspection requirement; anything else
            // sets it, so the firearm must pass again before clearance.
            statement->setBoolean(7, !passed);
            statement->setBoolean(8, openMaintenance);
            statement->setInt(9, actorUserId);
            statement->setInt64(10, id);
            statement->executeUpdate();

            appendEvent(connection, id, "INSPECTION",
                        firearm.lastInspectionResult, result, reference,
                        "Inspection date: " + date +
                            (nextDueDate.empty()
                                 ? std::string()
                                 : "; next due: " + nextDueDate) +
                            ". " + notes,
                        actorUserId);
            if (takeOutOfService)
                appendEvent(connection, id, "STATUS_CHANGED", firearm.status,
                            "OUT_OF_SERVICE", reference,
                            "Automatically removed from service after "
                            "inspection result " + result + ".",
                            actorUserId);
        });
    });
}

void FirearmRepository::recordMaintenance(
    long long id, const std::string& date,
    const std::string& maintenanceStatus, const std::string& reference,
    const std::string& notes, int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm firearm = fetchFirearm(connection, id, true);
            if (firearm.status == "DISPOSED" ||
                firearm.status == "TRANSFERRED")
                throw ConstraintViolation("Closed firearm records cannot be maintained.");

            const bool completed = maintenanceStatus == "COMPLETED";
            const bool takeOutOfService =
                !completed && firearm.status == "ACTIVE";
            // Open maintenance withdraws the firearm; finished maintenance on
            // a withheld firearm still needs a passing inspection.
            const bool withheld = !completed || firearm.status != "ACTIVE" ||
                                  !firearm.clearedForService;

            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET maintenance_status = ?, "
                    "maintenance_completed_date = "
                    "IF(?, ?, maintenance_completed_date), "
                    "asset_status = IF(?, 'OUT_OF_SERVICE', asset_status), "
                    "cleared_for_service = IF(?, 0, cleared_for_service), "
                    "reinspection_required = IF(?, 1, reinspection_required), "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setString(1, maintenanceStatus);
            statement->setBoolean(2, completed);
            statement->setString(3, date);
            statement->setBoolean(4, takeOutOfService);
            statement->setBoolean(5, !completed);
            statement->setBoolean(6, withheld);
            statement->setInt(7, actorUserId);
            statement->setInt64(8, id);
            statement->executeUpdate();

            appendEvent(connection, id, "MAINTENANCE",
                        firearm.maintenanceStatus, maintenanceStatus,
                        reference,
                        "Maintenance date: " + date + ". " + notes,
                        actorUserId);
            if (takeOutOfService)
                appendEvent(connection, id, "STATUS_CHANGED", firearm.status,
                            "OUT_OF_SERVICE", reference,
                            "Automatically removed from service for "
                            "maintenance.",
                            actorUserId);
        });
    });
}

void FirearmRepository::clearForService(long long id, const std::string& notes,
                                        int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, id, true);
            if (previous.status != "OUT_OF_SERVICE")
                throw ConstraintViolation(
                    "Only an out-of-service firearm can be cleared for service.");
            if (previous.maintenanceStatus == "PENDING" ||
                previous.maintenanceStatus == "IN_PROGRESS")
                throw ConstraintViolation(
                    "Maintenance must be completed before clearance.");
            if (previous.reinspectionRequired)
                throw ConstraintViolation(
                    "A passing inspection must be recorded before clearance.");

            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET asset_status = 'ACTIVE', "
                    "cleared_for_service = 1, reinspection_required = 0, "
                    "cleared_by = ?, cleared_at = CURRENT_TIMESTAMP, "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setInt(1, actorUserId);
            statement->setInt(2, actorUserId);
            statement->setInt64(3, id);
            statement->executeUpdate();
            appendEvent(connection, id, "CLEARANCE", "OUT_OF_SERVICE",
                        "ACTIVE", "", notes, actorUserId);
        });
    });
}

void FirearmRepository::transfer(
    long long id, const std::string& newOwner,
    const std::string& registrationReference, const std::string& notes,
    int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, id, true);
            if (previous.status != "ACTIVE")
                throw ConstraintViolation("Only active firearms can be transferred.");
            if (previous.custodyStatus == "ISSUED")
                throw ConstraintViolation(
                    "An issued firearm cannot be transferred or disposed. "
                    "Record its return first.");
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET ownership_info = ?, "
                    "registration_reference = ?, asset_status = 'TRANSFERRED', "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setString(1, newOwner);
            statement->setString(2, registrationReference);
            statement->setInt(3, actorUserId);
            statement->setInt64(4, id);
            statement->executeUpdate();
            appendEvent(connection, id, "TRANSFER", previous.ownership,
                        newOwner,
                        previous.registrationReference + " -> " +
                            registrationReference,
                        notes, actorUserId);
        });
    });
}

void FirearmRepository::dispose(
    long long id, const std::string& reference, const std::string& notes,
    int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, id, true);
            if (previous.status != "ACTIVE" &&
                previous.status != "OUT_OF_SERVICE")
                throw ConstraintViolation(
                    "Only active or out-of-service firearms can be disposed.");
            if (previous.custodyStatus == "ISSUED")
                throw ConstraintViolation(
                    "An issued firearm cannot be transferred or disposed. "
                    "Record its return first.");
            std::unique_ptr<sql::PreparedStatement> statement(
                connection.prepareStatement(
                    "UPDATE firearms SET asset_status = 'DISPOSED', "
                    "updated_by = ? WHERE firearm_id = ?"));
            statement->setInt(1, actorUserId);
            statement->setInt64(2, id);
            statement->executeUpdate();
            appendEvent(connection, id, "DISPOSAL", previous.status,
                        "DISPOSED", reference, notes, actorUserId);
        });
    });
}

void FirearmRepository::issueFirearm(
    long long firearmId, const std::string& issuedTo,
    const std::string& location, const std::string& remarks,
    int actorUserId)
{
    guarded([&]
    {
        sql::Connection& connection = m_db.get();
        transaction(connection, [&]
        {
            const Firearm previous = fetchFirearm(connection, firearmId, true);
            if (previous.status == "OUT_OF_SERVICE" ||
                !previous.clearedForService)
                throw ConstraintViolation(
                    "This firearm is out of service and cannot be issued "
                    "until an authorized user records its clearance.");
            if (previous.status != "ACTIVE")
                throw ConstraintViolation("Only active firearms can be issued.");
            if (previous.custodyStatus != "IN_STORAGE")
                throw ConstraintViolation("Only firearms in storage can be issued.");
            {
                // Evaluated by the database so the check uses the server date.
                std::unique_ptr<sql::PreparedStatement> overdue(
                    connection.prepareStatement(
                        "SELECT COUNT(*) FROM firearms WHERE firearm_id = ? "
                        "AND next_inspection_due IS NOT NULL "
                        "AND next_inspection_due < CURDATE()"));
                overdue->setInt64(1, firearmId);
                std::unique_ptr<sql::ResultSet> overdueResult(
                    overdue->executeQuery());
                if (overdueResult->next() && overdueResult->getInt64(1) > 0)
                    throw ConstraintViolation(
                        "The scheduled inspection for this firearm is "
                        "overdue. Record a passing inspection before issuing.");
            }

            std::unique_ptr<sql::PreparedStatement> insertStatement(
                connection.prepareStatement(
                    "INSERT INTO firearm_issues "
                    "(firearm_id, issued_to, issued_by, issued_at, issue_remarks) "
                    "VALUES (?, ?, ?, CURRENT_TIMESTAMP, ?)"));
            insertStatement->setInt64(1, firearmId);
            insertStatement->setString(2, issuedTo);
            insertStatement->setInt(3, actorUserId);
            insertStatement->setString(4, remarks);
            insertStatement->executeUpdate();

            std::unique_ptr<sql::PreparedStatement> updateStatement(
                connection.prepareStatement(
                    "UPDATE firearms "
                    "SET custody_status = 'ISSUED', "
                    "    current_custodian = ?, "
                    "    storage_location = ?, "
                    "    updated_by = ? "
                    "WHERE firearm_id = ?"));
            updateStatement->setString(1, issuedTo);
            updateStatement->setString(2, location);
            updateStatement->setInt(3, actorUserId);
            updateStatement->setInt64(4, firearmId);
            if (updateStatement->executeUpdate() != 1)
                throw ConstraintViolation(
                    "The firearm record could not be updated.");

            Firearm next = previous;
            next.custodyStatus = "ISSUED";
            next.currentCustodian = issuedTo;
            next.storageLocation = location;
            appendEvent(connection, firearmId, "CUSTODY_CHANGED",
                        custodyLabel(previous), custodyLabel(next), "",
                        remarks, actorUserId);
        });
    });
}

long long FirearmRepository::returnFirearm(
    long long issueId, const std::string& returnCondition,
    const std::string& remarks, const std::string& location,
    int actorUserId)
{
    return guarded([&]() -> long long
    {
        sql::Connection& connection = m_db.get();

        return transaction(connection, [&]() -> long long
        {
            std::unique_ptr<sql::PreparedStatement> issueStatement(
                connection.prepareStatement(
                    "SELECT firearm_issue_id, firearm_id, returned_at "
                    "FROM firearm_issues WHERE firearm_issue_id = ? FOR UPDATE"));
            issueStatement->setInt64(1, issueId);
            std::unique_ptr<sql::ResultSet> issueResult(issueStatement->executeQuery());
            if (!issueResult->next())
                throw NotFoundError("Firearm issuance record not found.");
            const long long firearmId = issueResult->getInt64(2);
            const bool alreadyReturned = !issueResult->isNull(3);
            if (alreadyReturned)
                throw ConstraintViolation("This issuance has already been returned.");

            const Firearm previous = fetchFirearm(connection, firearmId, true);
            if (previous.custodyStatus != "ISSUED")
                throw ConstraintViolation("Firearm is not currently issued.");

            std::unique_ptr<sql::PreparedStatement> updateIssue(
                connection.prepareStatement(
                    "UPDATE firearm_issues "
                    "SET returned_at = CURRENT_TIMESTAMP, "
                    "    received_by = ?, "
                    "    return_condition = ?, "
                    "    return_remarks = ? "
                    "WHERE firearm_issue_id = ? "
                    "  AND returned_at IS NULL"));
            updateIssue->setInt(1, actorUserId);
            updateIssue->setString(2, returnCondition);
            updateIssue->setString(3, remarks);
            updateIssue->setInt64(4, issueId);
            if (updateIssue->executeUpdate() != 1)
                throw ConstraintViolation("This issuance has already been returned.");

            const std::string newCustodyStatus =
                (returnCondition == "GOOD") ? "IN_STORAGE" : "IN_REPAIR";

            // A firearm returned damaged or needing inspection is withdrawn
            // from service (an ACTIVE one becomes OUT_OF_SERVICE; a LOST one
            // keeps its status) until it is repaired, re-inspected and cleared.
            const bool withhold = returnCondition != "GOOD";
            const bool takeOutOfService =
                withhold && previous.status == "ACTIVE";
            const bool openMaintenance =
                returnCondition == "DAMAGED" &&
                (previous.maintenanceStatus == "NONE" ||
                 previous.maintenanceStatus == "COMPLETED");

            std::unique_ptr<sql::PreparedStatement> updateFirearm(
                connection.prepareStatement(
                    "UPDATE firearms "
                    "SET custody_status = ?, "
                    "    current_custodian = '', "
                    "    storage_location = ?, "
                    "    asset_status = IF(?, 'OUT_OF_SERVICE', asset_status), "
                    "    cleared_for_service = IF(?, 0, cleared_for_service), "
                    "    reinspection_required = "
                    "        IF(?, 1, reinspection_required), "
                    "    maintenance_status = "
                    "        IF(?, 'PENDING', maintenance_status), "
                    "    updated_by = ? "
                    "WHERE firearm_id = ?"));
            updateFirearm->setString(1, newCustodyStatus);
            updateFirearm->setString(2, location);
            updateFirearm->setBoolean(3, takeOutOfService);
            updateFirearm->setBoolean(4, withhold);
            updateFirearm->setBoolean(5, withhold);
            updateFirearm->setBoolean(6, openMaintenance);
            updateFirearm->setInt(7, actorUserId);
            updateFirearm->setInt64(8, firearmId);
            if (updateFirearm->executeUpdate() != 1)
                throw ConstraintViolation(
                    "The firearm record could not be updated.");

            Firearm next = previous;
            next.custodyStatus = newCustodyStatus;
            next.currentCustodian.clear();
            next.storageLocation = location;
            appendEvent(connection, firearmId, "CUSTODY_CHANGED",
                        custodyLabel(previous), custodyLabel(next), "",
                        remarks, actorUserId);
            if (takeOutOfService)
                appendEvent(connection, firearmId, "STATUS_CHANGED",
                            previous.status, "OUT_OF_SERVICE", "",
                            "Automatically removed from service: returned as " +
                                returnCondition + ".",
                            actorUserId);

            return firearmId;
        });
    });
}

