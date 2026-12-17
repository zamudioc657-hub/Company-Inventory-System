#pragma once

#include <string>
#include <vector>

struct FirearmEvent
{
    long long id = 0;
    std::string type;
    std::string previousValue;
    std::string newValue;
    std::string reference;
    std::string details;
    std::string performedBy;
    std::string occurredAt;
};

struct FirearmIssue
{
    long long id = 0;
    long long firearmId = 0;

    std::string issuedTo;
    std::string issuedBy;
    std::string issuedAt;

    std::string returnedAt;
    std::string receivedBy;

    std::string returnCondition;

    std::string issueRemarks;
    std::string returnRemarks;
};

struct Firearm
{
    long long id = 0;
    std::string assetId;
    std::string manufacturer;
    std::string model;
    std::string serialNumber;
    std::string caliber;
    std::string acquisitionDate;
    std::string acquisitionSource;
    std::string ownership;
    std::string registrationReference;
    // ACTIVE, LOST, OUT_OF_SERVICE, DISPOSED or TRANSFERRED. Only ACTIVE
    // firearms that are also cleared for service may be issued.
    std::string status = "ACTIVE";
    std::string custodyStatus = "IN_STORAGE";
    std::string currentCustodian;
    std::string storageLocation;

    // Inspection controls (dates are YYYY-MM-DD, empty when not recorded).
    std::string lastInspectionDate;
    std::string nextInspectionDue;
    std::string lastInspectionResult;   // PASS, FAIL, NEEDS_MAINTENANCE or empty
    std::string lastInspectedBy;        // display name of the recording user

    // Maintenance controls.
    std::string maintenanceStatus = "NONE"; // NONE, PENDING, IN_PROGRESS, COMPLETED
    std::string maintenanceCompletedDate;

    // Return-to-service clearance. A firearm that is out of service is never
    // cleared; clearing requires the firearms.clear_service permission.
    bool clearedForService = true;
    bool reinspectionRequired = false;  // a passing inspection is still needed
    std::string clearedBy;
    std::string clearedAt;

    std::string createdAt;
    std::string updatedAt;
    std::vector<FirearmEvent> events;
    std::vector<FirearmIssue> issues;
};
