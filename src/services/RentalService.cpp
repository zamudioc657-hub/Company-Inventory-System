#include "RentalService.h"

#include "../core/Errors.h"
#include "../core/Util.h"
#include "Validation.h"

namespace {

// the type sent by the form, or "fallback" when none was sent
std::string readType(const Json& body, const std::string& fallback) {
    std::string type = body.at("equipment_type").str(fallback);
    for (const char* known : {"pistol", "rifle", "shotgun", "sniper", "earmuffs", "eyewear", "holster", "other"})
        if (type == known) return type;
    throw badRequest("Choose a valid equipment type.");
}

}  // namespace

bool RentalService::isFirearm(const std::string& type) {
    return type == "pistol" || type == "rifle" || type == "shotgun" || type == "sniper";
}

ServiceItem RentalService::saveService(long long id, const Json& body) {
    if (id > 0 && !repo_.service(id)) throw notFound("Service not found.");
    ServiceItem s;
    s.id = id;
    s.name = validate::text(body, "name", "Service name", 120);
    s.priceCents = validate::money(body, "price", "Price");
    s.status = body.at("status").str("active");
    if (s.status != "active" && s.status != "inactive") throw badRequest("Invalid service status.");
    if (repo_.serviceNameTaken(s.name, id)) throw conflict("A service named '" + s.name + "' already exists.");
    if (id > 0) repo_.updateService(s);
    else s.id = repo_.insertService(s, util::nowTimestamp());
    return *repo_.service(s.id);
}

RentalAsset RentalService::saveAsset(long long id, const Json& body) {
    auto existing = id > 0 ? repo_.asset(id) : std::nullopt;
    if (id > 0 && !existing) throw notFound("Equipment not found.");
    RentalAsset a;
    a.id = id;
    a.code = validate::text(body, "asset_code", "Equipment code", 40);
    if (!validate::simpleToken(a.code))
        throw badRequest("Equipment code may only contain letters, numbers, dot, dash and underscore.");
    a.name = validate::text(body, "name", "Equipment name", 150);
    a.rateCents = validate::money(body, "rate", "Rental fee");
    a.units = validate::whole(body, "units", "Number of units", 1, 1000, false, existing ? existing->units : 1);
    if (existing && a.units < existing->rentedUnits)
        throw conflict("More units than that are rented out right now.");
    a.type = readType(body, existing ? existing->type : "other");
    a.caliber = body.has("caliber") ? validate::text(body, "caliber", "Caliber", 30, false) : (existing ? existing->caliber : "");
    a.status = body.at("status").str("active");
    if (a.status != "active" && a.status != "maintenance" && a.status != "retired")
        throw badRequest("Invalid equipment status.");
    if (repo_.assetCodeTaken(a.code, id)) throw conflict("Another equipment already uses the code " + a.code + ".");
    if (id > 0) repo_.updateAsset(a);
    else a.id = repo_.insertAsset(a, util::nowTimestamp());
    return *repo_.asset(a.id);
}

// Shared by add and edit. An expiry that is already past is refused only when it is new or changed, so an
// old record can still have its notes or serial number corrected.
void RentalService::readEquipment(const Json& body, MemberEquipment& e, const std::string& oldExpiry) {
    e.description = validate::text(body, "description", "Equipment description", 150);
    e.type = readType(body, "other");
    // a firearm cannot be registered without its full gun info and a valid LTOPF
    const bool gun = isFirearm(e.type);
    e.model = validate::text(body, "model", "Model", 80, gun);
    e.caliber = validate::text(body, "caliber", "Caliber", 30, gun);
    e.serialNo = validate::text(body, "serial_no", "Serial number", 60, gun);
    e.ltopfControlNo = validate::text(body, "ltopf_control_no", "LTOPF control number", 40, gun);
    e.ltopfExpiry = validate::text(body, "ltopf_expiry", "LTOPF expiration date", 10, gun);
    if (!e.ltopfExpiry.empty()) {
        if (!util::isValidDate(e.ltopfExpiry)) throw badRequest("Enter a valid LTOPF expiration date.");
        if (e.ltopfExpiry != oldExpiry && e.ltopfExpiry < util::nowTimestamp().substr(0, 10))
            throw badRequest("This LTOPF has already expired.");
    }
    e.notes = validate::text(body, "notes", "Notes", 255, false);
}

MemberEquipment RentalService::addEquipment(long long memberId, const Json& body) {
    if (sales_.memberStatus(memberId).empty()) throw notFound("Member not found.");
    MemberEquipment e;
    e.memberId = memberId;
    readEquipment(body, e, "");
    e.id = repo_.insertEquipment(e, util::nowTimestamp());
    return e;
}

MemberEquipment RentalService::updateEquipment(long long id, const Json& body) {
    auto existing = repo_.equipment(id);
    if (!existing) throw notFound("Equipment not found.");
    MemberEquipment e = *existing;
    readEquipment(body, e, existing->ltopfExpiry);
    repo_.updateEquipment(e);
    return *repo_.equipment(id);
}
void RentalService::removeService(long long id, long long actorId) {
    if (!repo_.service(id)) throw notFound("Service not found.");
    if (repo_.inUse("service", id)) throw conflict("This service was sold, so the record must be kept. Set it to inactive instead.");
    repo_.remove("service", id, actorId);
}

void RentalService::removeAsset(long long id, long long actorId) {
    if (!repo_.asset(id)) throw notFound("Equipment not found.");
    if (repo_.inUse("rental_asset", id)) throw conflict("This equipment was rented out, so the record must be kept. Set it to retired instead.");
    repo_.remove("rental_asset", id, actorId);
}

void RentalService::removeEquipment(long long id, long long actorId) {
    if (!repo_.equipment(id)) throw notFound("Equipment not found.");
    if (repo_.inUse("customer_equipment", id)) throw conflict("This equipment is on a sale, so the record must be kept.");
    repo_.remove("customer_equipment", id, actorId);
}

Rental RentalService::returnRental(long long id, long long userId, const Json& body) {
    auto r = repo_.rental(id);
    if (!r) throw notFound("Rental not found.");
    if (r->status != "out") throw conflict("This rental is already closed.");
    std::string notes = validate::text(body, "notes", "Notes", 255, false);
    RentalRepository::Damage damage;
    damage.found = body.at("damaged").boolean();
    if (damage.found) {
        // a damaged return must say what is wrong, so the Damage reports list is never an empty promise
        damage.notes = validate::text(body, "damage_notes", "What is damaged", 255);
        damage.costCents = validate::money(body, "damage_cost", "Repair cost", false);
    }
    repo_.markReturned(id, userId, notes, util::nowTimestamp(), damage);
    return *repo_.rental(id);
}

Rental RentalService::markRepaired(long long id) {
    auto r = repo_.rental(id);
    if (!r || !r->damaged) throw notFound("Damage report not found.");
    if (r->damageStatus == "repaired") throw conflict("This damage was already marked as repaired.");
    repo_.markRepaired(id);
    return *repo_.rental(id);
}
