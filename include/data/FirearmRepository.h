#pragma once

#include "data/DatabaseConnection.h"
#include "data/IFirearmRepository.h"

class FirearmRepository : public IFirearmRepository
{
public:
    explicit FirearmRepository(DatabaseConnection& db);

    std::vector<Firearm> getAll() override;
    Firearm getById(long long id) override;
    long long create(const Firearm& firearm, int actorUserId) override;
    void update(const Firearm& firearm, int actorUserId) override;
    void recordCustody(long long id, const std::string& custodyStatus,
                       const std::string& custodian,
                       const std::string& location, const std::string& notes,
                       int actorUserId) override;
    void recordStatus(long long id, const std::string& status,
                      const std::string& notes, int actorUserId) override;
    void recordInspection(long long id, const std::string& date,
                          const std::string& result,
                          const std::string& nextDueDate,
                          const std::string& reference,
                          const std::string& notes, int actorUserId) override;
    void recordMaintenance(long long id, const std::string& date,
                           const std::string& maintenanceStatus,
                           const std::string& reference,
                           const std::string& notes, int actorUserId) override;
    void clearForService(long long id, const std::string& notes,
                         int actorUserId) override;
    void transfer(long long id, const std::string& newOwner,
                  const std::string& registrationReference,
                  const std::string& notes, int actorUserId) override;
    void dispose(long long id, const std::string& reference,
                 const std::string& notes, int actorUserId) override;
    void issueFirearm(
        long long firearmId,
        const std::string& issuedTo,
        const std::string& location,
        const std::string& remarks,
        int actorUserId
    ) override;
    long long returnFirearm(
        long long issueId,
        const std::string& returnCondition,
        const std::string& remarks,
        const std::string& location,
        int actorUserId
    ) override;

private:
    DatabaseConnection& m_db;
};
