#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"
#include "../models/Models.h"

// Services, rental equipment, member-owned equipment and rentals.
class RentalRepository {
public:
    explicit RentalRepository(Database& db) : db_(db) {}

    std::vector<ServiceItem> services();
    std::optional<ServiceItem> service(long long id);
    bool serviceNameTaken(const std::string& name, long long exceptId);
    long long insertService(const ServiceItem& s, const std::string& now);
    void updateService(const ServiceItem& s);

    std::vector<RentalAsset> assets();
    std::optional<RentalAsset> asset(long long id);
    bool assetCodeTaken(const std::string& code, long long exceptId);
    long long insertAsset(const RentalAsset& a, const std::string& now);
    void updateAsset(const RentalAsset& a);

    std::vector<MemberEquipment> equipmentOf(long long memberId);
    std::vector<MemberEquipment> allEquipment();  // every customer's own equipment, with the owner
    std::optional<MemberEquipment> equipment(long long id);
    long long insertEquipment(const MemberEquipment& e, const std::string& now);
    void updateEquipment(const MemberEquipment& e);
    // Used on a sale or a rental, so the record has to stay. entity: "service", "rental_asset" or "customer_equipment".
    bool inUse(const std::string& entity, long long id);
    void remove(const std::string& entity, long long id, long long actorId);  // goes to the Recycle Bin

    long long insertRental(long long assetId, long long saleId, long long memberId, const std::string& start,
                           const std::string& due);
    std::vector<Rental> rentals(bool openOnly, long long memberId = 0);
    std::optional<Rental> rental(long long id);
    // damage.found = the item came back damaged; it then appears under Damage reports
    struct Damage { bool found = false; std::string notes; long long costCents = 0; };
    void markReturned(long long id, long long userId, const std::string& notes, const std::string& now, const Damage& damage);
    std::vector<Rental> damaged();
    void markRepaired(long long id);
    void cancelForSale(long long saleId);

private:
    Database& db_;
};
