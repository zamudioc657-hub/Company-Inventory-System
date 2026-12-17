#include "desktop/FirearmActions.h"

#include <cmath>
#include <string>
#include <utility>

#include "application/ServiceErrors.h"

namespace
{
    long long requiredId(const json::Value& data, const char* key,
                         const char* label)
    {
        const json::Value* value = data.find(key);

        if (!value ||
            value->type != json::Value::Type::Number ||
            !std::isfinite(value->number) ||
            value->number != std::floor(value->number) ||
            value->number < 1 ||
            value->number > 9007199254740991.0)
        {
            throw ValidationError(
                std::string(label) +
                " must be a positive whole number.");
        }

        return static_cast<long long>(value->number);
    }

    long long requiredId(const json::Value& data)
    {
        return requiredId(data, "id", "ID");
    }

    std::string stringValue(const json::Value& data, const char* key,
                            const char* label)
    {
        const json::Value* value = data.find(key);
        if (!value || value->type == json::Value::Type::Null)
            return {};
        if (!value->isString())
            throw ValidationError(std::string(label) + " must be text.");
        return value->string;
    }

    int actorId(const json::Value& data,
                const FirearmUserProvider& userProvider)
    {
        const std::string token = stringValue(data, "sessionToken",
                                              "Session token");
        if (token.empty())
            throw ValidationError("Authentication required.");
        return userProvider(token).id;
    }

    Firearm parseFirearm(const json::Value& data)
    {
        Firearm firearm;
        firearm.assetId = stringValue(data, "assetId", "Asset ID");
        firearm.manufacturer =
            stringValue(data, "manufacturer", "Manufacturer");
        firearm.model = stringValue(data, "model", "Model");
        firearm.serialNumber =
            stringValue(data, "serialNumber", "Serial number");
        firearm.caliber = stringValue(data, "caliber", "Caliber");
        firearm.acquisitionDate =
            stringValue(data, "acquisitionDate", "Acquisition date");
        firearm.acquisitionSource =
            stringValue(data, "acquisitionSource", "Acquisition source");
        firearm.ownership = stringValue(data, "ownership", "Ownership");
        firearm.registrationReference =
            stringValue(data, "registrationReference", "Registration reference");
        firearm.status = stringValue(data, "status", "Status");
        if (firearm.status.empty())
            firearm.status = "ACTIVE";
        firearm.custodyStatus =
            stringValue(data, "custodyStatus", "Custody status");
        if (firearm.custodyStatus.empty())
            firearm.custodyStatus = "IN_STORAGE";
        firearm.currentCustodian =
            stringValue(data, "currentCustodian", "Current custodian");
        firearm.storageLocation =
            stringValue(data, "storageLocation", "Storage location");
        return firearm;
    }

    std::string toJson(const FirearmEvent& event)
    {
        return "{\"id\":" + std::to_string(event.id) +
               ",\"type\":" + json::quote(event.type) +
               ",\"previousValue\":" + json::quote(event.previousValue) +
               ",\"newValue\":" + json::quote(event.newValue) +
               ",\"reference\":" + json::quote(event.reference) +
               ",\"details\":" + json::quote(event.details) +
               ",\"performedBy\":" + json::quote(event.performedBy) +
               ",\"occurredAt\":" + json::quote(event.occurredAt) + "}";
    }

    std::string toJson(const FirearmIssue& issue)
    {
        return "{\"id\":" + std::to_string(issue.id) +
               ",\"firearmId\":" + std::to_string(issue.firearmId) +
               ",\"issuedTo\":" + json::quote(issue.issuedTo) +
               ",\"issuedBy\":" + json::quote(issue.issuedBy) +
               ",\"issuedAt\":" + json::quote(issue.issuedAt) +
               ",\"returnedAt\":" +
               (issue.returnedAt.empty() ? std::string("null")
                                         : json::quote(issue.returnedAt)) +
               ",\"receivedBy\":" + json::quote(issue.receivedBy) +
               ",\"returnCondition\":" + json::quote(issue.returnCondition) +
               ",\"issueRemarks\":" + json::quote(issue.issueRemarks) +
               ",\"returnRemarks\":" + json::quote(issue.returnRemarks) + "}";
    }
    std::string toJson(const Firearm& firearm)
    {
        std::string result =
            "{\"id\":" + std::to_string(firearm.id) +
            ",\"assetId\":" + json::quote(firearm.assetId) +
            ",\"manufacturer\":" + json::quote(firearm.manufacturer) +
            ",\"model\":" + json::quote(firearm.model) +
            ",\"serialNumber\":" + json::quote(firearm.serialNumber) +
            ",\"caliber\":" + json::quote(firearm.caliber) +
            ",\"acquisitionDate\":" + json::quote(firearm.acquisitionDate) +
            ",\"acquisitionSource\":" +
            json::quote(firearm.acquisitionSource) +
            ",\"ownership\":" + json::quote(firearm.ownership) +
            ",\"registrationReference\":" +
            json::quote(firearm.registrationReference) +
            ",\"status\":" + json::quote(firearm.status) +
            ",\"custodyStatus\":" + json::quote(firearm.custodyStatus) +
            ",\"currentCustodian\":" +
            json::quote(firearm.currentCustodian) +
            ",\"storageLocation\":" + json::quote(firearm.storageLocation) +
            ",\"lastInspectionDate\":" +
            json::quote(firearm.lastInspectionDate) +
            ",\"nextInspectionDue\":" +
            json::quote(firearm.nextInspectionDue) +
            ",\"lastInspectionResult\":" +
            json::quote(firearm.lastInspectionResult) +
            ",\"lastInspectedBy\":" + json::quote(firearm.lastInspectedBy) +
            ",\"maintenanceStatus\":" +
            json::quote(firearm.maintenanceStatus) +
            ",\"maintenanceCompletedDate\":" +
            json::quote(firearm.maintenanceCompletedDate) +
            ",\"clearedForService\":" +
            (firearm.clearedForService ? "true" : "false") +
            ",\"reinspectionRequired\":" +
            (firearm.reinspectionRequired ? "true" : "false") +
            ",\"clearedBy\":" + json::quote(firearm.clearedBy) +
            ",\"clearedAt\":" + json::quote(firearm.clearedAt) +
            ",\"createdAt\":" + json::quote(firearm.createdAt) +
            ",\"updatedAt\":" + json::quote(firearm.updatedAt) +
            ",\"events\":[";
        bool first = true;
        for (const FirearmEvent& event : firearm.events)
        {
            if (!first)
                result += ',';
            first = false;
            result += toJson(event);
        }
        result += "],\"issues\":[";
        first = true;
        for (const FirearmIssue& issue : firearm.issues)
        {
            if (!first)
                result += ',';
            first = false;
            result += toJson(issue);
        }
        return result + "]}";
    }

    std::string changedResult(Firearm firearm)
    {
        return toJson(firearm);
    }

    std::string requiredValue(const json::Value& data, const char* key,
                              const char* label)
    {
        std::string value = stringValue(data, key, label);
        if (value.empty())
            throw ValidationError(std::string(label) + " is required.");
        return value;
    }
}

void registerFirearmActions(MessageHandler& handler,
                            FirearmServiceProvider serviceProvider,
                            FirearmUserProvider userProvider)
{
    handler.registerAction(
        "list_firearms",
        [serviceProvider](const json::Value&) -> std::string
        {
            std::string result = "{\"firearms\":[";
            bool first = true;
            for (const Firearm& firearm : serviceProvider().listFirearms())
            {
                if (!first)
                    result += ',';
                first = false;
                result += toJson(firearm);
            }
            return result + "]}";
        });

    handler.registerAction(
        "get_firearm",
        [serviceProvider](const json::Value& data) -> std::string
        {
            return toJson(serviceProvider().getFirearm(requiredId(data)));
        });

    handler.registerAction(
        "create_firearm",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return toJson(serviceProvider().createFirearm(
                parseFirearm(data),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "update_firearm",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            Firearm firearm = parseFirearm(data);
            firearm.id = requiredId(data);
            return toJson(serviceProvider().updateFirearm(
                std::move(firearm),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "record_firearm_custody",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().recordCustody(
                requiredId(data),
                requiredValue(data, "custodyStatus", "Custody status"),
                stringValue(data, "currentCustodian", "Current custodian"),
                requiredValue(data, "storageLocation", "Storage location"),
                stringValue(data, "notes", "Notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "record_firearm_status",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().recordStatus(
                requiredId(data), requiredValue(data, "status", "Status"),
                stringValue(data, "notes", "Notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "record_firearm_inspection",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().recordInspection(
                requiredId(data), requiredValue(data, "date", "Inspection date"),
                requiredValue(data, "result", "Inspection result"),
                stringValue(data, "nextDueDate", "Next inspection due date"),
                stringValue(data, "reference", "Inspection reference"),
                requiredValue(data, "notes", "Inspection notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "record_firearm_maintenance",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().recordMaintenance(
                requiredId(data),
                requiredValue(data, "date", "Maintenance date"),
                requiredValue(data, "maintenanceStatus", "Maintenance status"),
                stringValue(data, "reference", "Maintenance reference"),
                requiredValue(data, "notes", "Maintenance notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "clear_firearm_service",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().clearForService(
                requiredId(data),
                requiredValue(data, "notes", "Clearance notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "transfer_firearm",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().transfer(
                requiredId(data), requiredValue(data, "newOwner", "New owner"),
                stringValue(data, "registrationReference",
                            "Registration reference"),
                requiredValue(data, "notes", "Transfer notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "dispose_firearm",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().dispose(
                requiredId(data),
                stringValue(data, "reference", "Disposal reference"),
                requiredValue(data, "notes", "Disposal notes"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "issue_firearm",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().issueFirearm(
                requiredId(data, "firearmId", "Firearm ID"),
                requiredValue(data, "issuedTo", "Issued recipient"),
                requiredValue(data, "storageLocation", "Storage location"),
                stringValue(data, "remarks", "Remarks"),
                actorId(data, userProvider)));
        });

    handler.registerAction(
        "return_firearm",
        [serviceProvider, userProvider](const json::Value& data) -> std::string
        {
            return changedResult(serviceProvider().returnFirearm(
                requiredId(data, "issueId", "Issuance ID"),
                requiredValue(data, "returnCondition", "Return condition"),
                stringValue(data, "remarks", "Remarks"),
                requiredValue(data, "storageLocation", "Storage location"),
                actorId(data, userProvider)));
        });
}
