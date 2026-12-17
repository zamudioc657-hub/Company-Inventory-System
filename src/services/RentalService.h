#pragma once

#include <string>

#include "../core/Json.h"
#include "../repositories/RentalRepository.h"
#include "../repositories/SaleRepository.h"

// Catalog of services and rental equipment, member-owned equipment, and returns.
// Renting something out happens at checkout (SalesService).
class RentalService {
public:
    RentalService(RentalRepository& repo, SaleRepository& sales) : repo_(repo), sales_(sales) {}

    // pistol, rifle, shotgun and sniper are firearms; the rest are other gear
    static bool isFirearm(const std::string& type);

    ServiceItem saveService(long long id, const Json& body);  // id 0 = new
    RentalAsset saveAsset(long long id, const Json& body);
    MemberEquipment addEquipment(long long memberId, const Json& body);
    MemberEquipment updateEquipment(long long id, const Json& body);  // the owner stays; everything else can be corrected
    // Delete (to the Recycle Bin). Anything already used on a sale or rental must stay: set it inactive or retired instead.
    void removeService(long long id, long long actorId);
    void removeAsset(long long id, long long actorId);
    void removeEquipment(long long id, long long actorId);
    // body: { notes, damaged, damage_notes, damage_cost }; a damaged return is listed under Damage reports
    Rental returnRental(long long id, long long userId, const Json& body);
    Rental markRepaired(long long id);

private:
    void readEquipment(const Json& body, MemberEquipment& e, const std::string& oldExpiry);
    RentalRepository& repo_;
    SaleRepository& sales_;
};
