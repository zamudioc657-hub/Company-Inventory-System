#pragma once

#include <string>
#include <vector>

#include "data/IFirearmRepository.h"

class FirearmService
{
public:
    explicit FirearmService(IFirearmRepository& repository);

    std::vector<Firearm> listFirearms();
    Firearm getFirearm(long long id);
    Firearm createFirearm(Firearm firearm, int actorUserId);
    Firearm updateFirearm(Firearm firearm, int actorUserId);
    Firearm recordCustody(long long id, std::string custodyStatus,
                          std::string custodian, std::string location,
                          std::string notes, int actorUserId);
    Firearm recordStatus(long long id, std::string status,
                         std::string notes, int actorUserId);
    // result: PASS, FAIL or NEEDS_MAINTENANCE. nextDueDate may be empty.
    // A non-passing result removes an ACTIVE firearm from service.
    Firearm recordInspection(long long id, std::string date,
                             std::string result, std::string nextDueDate,
                             std::string reference, std::string notes,
                             int actorUserId);
    // maintenanceStatus: PENDING, IN_PROGRESS or COMPLETED. Open maintenance
    // removes an ACTIVE firearm from service.
    Firearm recordMaintenance(long long id, std::string date,
                              std::string maintenanceStatus,
                              std::string reference, std::string notes,
                              int actorUserId);
    // Returns an OUT_OF_SERVICE firearm to ACTIVE. The caller must already
    // hold firearms.clear_service (enforced by the action layer).
    Firearm clearForService(long long id, std::string notes, int actorUserId);
    Firearm transfer(long long id, std::string newOwner,
                     std::string registrationReference, std::string notes,
                     int actorUserId);
    Firearm dispose(long long id, std::string reference, std::string notes,
                     int actorUserId);
    Firearm issueFirearm(long long firearmId, std::string issuedTo,
                         std::string location, std::string remarks,
                         int actorUserId);
    Firearm returnFirearm(long long issueId, std::string returnCondition,
                          std::string remarks, std::string location,
                          int actorUserId);


private:
    static void validate(Firearm& firearm);
    static void validateActor(int actorUserId);
    static void validateNotes(const std::string& notes);
    static void validateDate(const std::string& date, const char* label);

    IFirearmRepository& m_repository;
};
