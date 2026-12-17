#include "RentalRepository.h"

#include "../core/Util.h"
#include "RecycleBin.h"

namespace {

ServiceItem serviceFrom(const Row& r) {
    ServiceItem s;
    s.id = r.i64("id");
    s.name = r.str("name");
    s.priceCents = r.cents("price");
    s.status = r.str("status");
    return s;
}

const char* kAssetSelect =
    "SELECT a.id, a.asset_code, a.name, a.rate, a.status, a.units, a.equipment_type, a.caliber, "
    "(SELECT COUNT(*) FROM rentals r WHERE r.asset_id = a.id AND r.status = 'out') AS open_rentals "
    "FROM rental_assets a ";

RentalAsset assetFrom(const Row& r) {
    RentalAsset a;
    a.id = r.i64("id");
    a.code = r.str("asset_code");
    a.name = r.str("name");
    a.rateCents = r.cents("rate");
    a.status = r.str("status");
    a.units = r.i64("units");
    a.type = r.str("equipment_type");
    a.caliber = r.str("caliber");
    a.rentedUnits = r.i64("open_rentals");
    a.rented = a.rentedUnits >= a.units;
    return a;
}

const char* kEquipmentSelect =
    "SELECT e.id, e.member_id, e.description, e.serial_no, e.equipment_type, e.caliber, e.notes, e.created_at, "
    "e.model, e.ltopf_expiry, e.ltopf_control_no, "
    "m.full_name AS member_name, m.member_no "
    "FROM member_equipment e JOIN members m ON m.id = e.member_id ";

MemberEquipment equipmentFrom(const Row& r) {
    MemberEquipment e;
    e.id = r.i64("id");
    e.memberId = r.i64("member_id");
    e.description = r.str("description");
    e.serialNo = r.str("serial_no");
    e.type = r.str("equipment_type");
    e.caliber = r.str("caliber");
    e.notes = r.str("notes");
    e.model = r.str("model");
    e.ltopfExpiry = r.str("ltopf_expiry");
    e.ltopfControlNo = r.str("ltopf_control_no");
    e.createdAt = r.str("created_at");
    e.memberName = r.str("member_name");
    e.memberNo = r.str("member_no");
    return e;
}

const char* kRentalSelect =
    "SELECT r.id, r.asset_id, r.sale_id, r.member_id, r.started_at, r.due_at, r.returned_at, r.return_notes, r.status, "
    "r.damaged, r.damage_notes, r.damage_cost, r.damage_status, "
    "a.asset_code, a.name AS asset_name, m.full_name AS member_name, s.transaction_no, "
    "su.full_name AS released_by_name, ru.full_name AS returned_by_name "
    "FROM rentals r JOIN rental_assets a ON a.id = r.asset_id JOIN members m ON m.id = r.member_id "
    "JOIN sales s ON s.id = r.sale_id JOIN users su ON su.id = s.user_id LEFT JOIN users ru ON ru.id = r.returned_by ";

Rental rentalFrom(const Row& r) {
    Rental x;
    x.id = r.i64("id");
    x.assetId = r.i64("asset_id");
    x.saleId = r.i64("sale_id");
    x.memberId = r.i64("member_id");
    x.startedAt = r.str("started_at");
    x.dueAt = r.str("due_at");
    x.returnedAt = r.str("returned_at");
    x.returnNotes = r.str("return_notes");
    x.status = r.str("status");
    x.assetCode = r.str("asset_code");
    x.assetName = r.str("asset_name");
    x.memberName = r.str("member_name");
    x.transactionNo = r.str("transaction_no");
    x.releasedBy = r.str("released_by_name");
    x.returnedBy = r.str("returned_by_name");
    x.damaged = r.i64("damaged") != 0;
    x.damageNotes = r.str("damage_notes");
    x.damageCostCents = r.cents("damage_cost");
    x.damageStatus = r.str("damage_status");
    return x;
}

}  // namespace

std::vector<ServiceItem> RentalRepository::services() {
    std::vector<ServiceItem> out;
    for (const auto& r : db_.query("SELECT id, name, price, status FROM services ORDER BY name")) out.push_back(serviceFrom(r));
    return out;
}

std::optional<ServiceItem> RentalRepository::service(long long id) {
    auto rows = db_.query("SELECT id, name, price, status FROM services WHERE id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return serviceFrom(rows.front());
}

bool RentalRepository::serviceNameTaken(const std::string& name, long long exceptId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM services WHERE LOWER(name) = LOWER(?) AND id <> ?", {name, exceptId}) > 0;
}

long long RentalRepository::insertService(const ServiceItem& s, const std::string& now) {
    db_.execute("INSERT INTO services (name, price, status, created_at) VALUES (?, ?, ?, ?)",
                {s.name, util::fromCents(s.priceCents), s.status, now});
    return db_.lastInsertId();
}

void RentalRepository::updateService(const ServiceItem& s) {
    db_.execute("UPDATE services SET name = ?, price = ?, status = ? WHERE id = ?",
                {s.name, util::fromCents(s.priceCents), s.status, s.id});
}

std::vector<RentalAsset> RentalRepository::assets() {
    std::vector<RentalAsset> out;
    for (const auto& r : db_.query(std::string(kAssetSelect) + "ORDER BY a.name, a.asset_code")) out.push_back(assetFrom(r));
    return out;
}

std::optional<RentalAsset> RentalRepository::asset(long long id) {
    auto rows = db_.query(std::string(kAssetSelect) + "WHERE a.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return assetFrom(rows.front());
}

bool RentalRepository::assetCodeTaken(const std::string& code, long long exceptId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM rental_assets WHERE LOWER(asset_code) = LOWER(?) AND id <> ?",
                         {code, exceptId}) > 0;
}

long long RentalRepository::insertAsset(const RentalAsset& a, const std::string& now) {
    db_.execute("INSERT INTO rental_assets (asset_code, name, rate, status, created_at, units, equipment_type, caliber) VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
                {a.code, a.name, util::fromCents(a.rateCents), a.status, now, a.units, a.type, a.caliber});
    return db_.lastInsertId();
}

void RentalRepository::updateAsset(const RentalAsset& a) {
    db_.execute("UPDATE rental_assets SET asset_code = ?, name = ?, rate = ?, status = ?, units = ?, equipment_type = ?, caliber = ? WHERE id = ?",
                {a.code, a.name, util::fromCents(a.rateCents), a.status, a.units, a.type, a.caliber, a.id});
}

std::vector<MemberEquipment> RentalRepository::equipmentOf(long long memberId) {
    std::vector<MemberEquipment> out;
    for (const auto& r : db_.query(std::string(kEquipmentSelect) + "WHERE e.member_id = ? ORDER BY e.description", {memberId}))
        out.push_back(equipmentFrom(r));
    return out;
}

std::vector<MemberEquipment> RentalRepository::allEquipment() {
    std::vector<MemberEquipment> out;
    for (const auto& r : db_.query(std::string(kEquipmentSelect) + "ORDER BY e.description, m.full_name")) out.push_back(equipmentFrom(r));
    return out;
}

std::optional<MemberEquipment> RentalRepository::equipment(long long id) {
    auto rows = db_.query(std::string(kEquipmentSelect) + "WHERE e.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return equipmentFrom(rows.front());
}

long long RentalRepository::insertEquipment(const MemberEquipment& e, const std::string& now) {
    db_.execute("INSERT INTO member_equipment (member_id, description, serial_no, created_at, equipment_type, caliber, notes, model, ltopf_expiry, ltopf_control_no) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                {e.memberId, e.description, e.serialNo, now, e.type, e.caliber, e.notes, e.model,
                 e.ltopfExpiry.empty() ? DbValue(nullptr) : DbValue(e.ltopfExpiry), e.ltopfControlNo});
    return db_.lastInsertId();
}

bool RentalRepository::inUse(const std::string& entity, long long id) {
    if (entity == "service") return db_.scalarInt("SELECT COUNT(*) AS v FROM sale_lines WHERE service_id = ?", {id}) > 0;
    if (entity == "rental_asset")
        return db_.scalarInt("SELECT COUNT(*) AS v FROM sale_lines WHERE rental_asset_id = ?", {id}) > 0 ||
               db_.scalarInt("SELECT COUNT(*) AS v FROM rentals WHERE asset_id = ?", {id}) > 0;
    return db_.scalarInt("SELECT COUNT(*) AS v FROM sale_lines WHERE member_equipment_id = ?", {id}) > 0;
}

void RentalRepository::remove(const std::string& entity, long long id, long long actorId) {
    // the table comes from this short list only, never from a request
    const char* table = entity == "service" ? "services" : entity == "rental_asset" ? "rental_assets" : "member_equipment";
    DbTransaction tx(db_);
    RecycleBin(db_).keep(entity, id, actorId);
    db_.execute(std::string("DELETE FROM ") + table + " WHERE id = ?", {id});
    tx.commit();
}

void RentalRepository::updateEquipment(const MemberEquipment& e) {
    db_.execute("UPDATE member_equipment SET description = ?, serial_no = ?, equipment_type = ?, caliber = ?, notes = ?, model = ?, ltopf_expiry = ?, ltopf_control_no = ? WHERE id = ?",
                {e.description, e.serialNo, e.type, e.caliber, e.notes, e.model,
                 e.ltopfExpiry.empty() ? DbValue(nullptr) : DbValue(e.ltopfExpiry), e.ltopfControlNo, e.id});
}

long long RentalRepository::insertRental(long long assetId, long long saleId, long long memberId,
                                         const std::string& start, const std::string& due) {
    db_.execute("INSERT INTO rentals (asset_id, sale_id, member_id, started_at, due_at, status) VALUES (?, ?, ?, ?, ?, 'out')",
                {assetId, saleId, memberId, start, due});
    return db_.lastInsertId();
}

std::vector<Rental> RentalRepository::rentals(bool openOnly, long long memberId) {
    std::string sql = std::string(kRentalSelect) + "WHERE 1 = 1 ";
    Params p;
    if (openOnly) sql += "AND r.status = 'out' ";
    if (memberId > 0) {
        sql += "AND r.member_id = ? ";
        p.push_back(memberId);
    }
    sql += openOnly ? "ORDER BY r.due_at" : "ORDER BY r.started_at DESC, r.id DESC LIMIT 500";
    std::vector<Rental> out;
    for (const auto& r : db_.query(sql, p)) out.push_back(rentalFrom(r));
    return out;
}

std::optional<Rental> RentalRepository::rental(long long id) {
    auto rows = db_.query(std::string(kRentalSelect) + "WHERE r.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return rentalFrom(rows.front());
}

void RentalRepository::markReturned(long long id, long long userId, const std::string& notes, const std::string& now,
                                    const Damage& damage) {
    db_.execute("UPDATE rentals SET status = 'returned', returned_at = ?, returned_by = ?, return_notes = ?, "
                "damaged = ?, damage_notes = ?, damage_cost = ?, damage_status = ? WHERE id = ? AND status = 'out'",
                {now, userId, notes, damage.found ? 1 : 0, damage.notes, util::fromCents(damage.costCents),
                 damage.found ? "open" : "", id});
}

std::vector<Rental> RentalRepository::damaged() {
    std::vector<Rental> out;
    for (const auto& r : db_.query(std::string(kRentalSelect) + "WHERE r.damaged = 1 ORDER BY r.returned_at DESC, r.id DESC LIMIT 500"))
        out.push_back(rentalFrom(r));
    return out;
}

void RentalRepository::markRepaired(long long id) {
    db_.execute("UPDATE rentals SET damage_status = 'repaired' WHERE id = ? AND damaged = 1", {id});
}

void RentalRepository::cancelForSale(long long saleId) {
    db_.execute("UPDATE rentals SET status = 'cancelled' WHERE sale_id = ? AND status = 'out'", {saleId});
}
