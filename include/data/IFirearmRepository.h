#pragma once

#include <string>
#include <vector>

#include "data/RepositoryErrors.h"
#include "domain/Firearm.h"

class IFirearmRepository
{
public:
    virtual ~IFirearmRepository() = default;

    virtual std::vector<Firearm> getAll() = 0;
    virtual Firearm getById(long long id) = 0;
    virtual long long create(const Firearm& firearm, int actorUserId) = 0;
    virtual void update(const Firearm& firearm, int actorUserId) = 0;
    virtual void recordCustody(long long id, const std::string& custodyStatus,
                               const std::string& custodian,
                               const std::string& location,
                               const std::string& notes, int actorUserId) = 0;
    virtual void recordStatus(long long id, const std::string& status,
                              const std::string& notes,
                              int actorUserId) = 0;
    // result is PASS, FAIL or NEEDS_MAINTENANCE. A result other than PASS
    // takes an ACTIVE firearm out of service in the same transaction.
    virtual void recordInspection(long long id, const std::string& date,
                                  const std::string& result,
                                  const std::string& nextDueDate,
                                  const std::string& reference,
                                  const std::string& notes,
                                  int actorUserId) = 0;
    // maintenanceStatus is PENDING, IN_PROGRESS or COMPLETED. Open
    // maintenance takes an ACTIVE firearm out of service.
    virtual void recordMaintenance(long long id, const std::string& date,
                                   const std::string& maintenanceStatus,
                                   const std::string& reference,
                                   const std::string& notes,
                                   int actorUserId) = 0;
    // Returns an OUT_OF_SERVICE firearm to ACTIVE and records who cleared it.
    virtual void clearForService(long long id, const std::string& notes,
                                 int actorUserId) = 0;
    virtual void transfer(long long id, const std::string& newOwner,
                          const std::string& registrationReference,
                          const std::string& notes, int actorUserId) = 0;
    virtual void dispose(long long id, const std::string& reference,
                          const std::string& notes, int actorUserId) = 0;
    virtual void issueFirearm(
        long long firearmId,
        const std::string& issuedTo,
        const std::string& location,
        const std::string& remarks,
        int actorUserId
    ) = 0;
    virtual long long returnFirearm(
        long long issueId,
        const std::string& returnCondition,
        const std::string& remarks,
        const std::string& location,
        int actorUserId
    ) = 0;
};
