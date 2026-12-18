#include "MemberService.h"

#include "../core/Errors.h"
#include "../core/Util.h"
#include "UploadService.h"
#include "Validation.h"

std::vector<Member> MemberService::list(const std::string& search, const std::string& status, const std::string& type,
                                        CustomerList* options) {
    validate::statusFilter(status);
    if (!type.empty() && type != "member" && type != "walkin") throw badRequest("Invalid customer type.");
    return members_.list(util::trim(search), status, type, options);
}

std::vector<Member> MemberService::walkins(const std::string& search, const std::string& status, const std::string& kind,
                                           CustomerList* options) {
    if (kind != "all" && kind != "new" && kind != "regular") throw badRequest("Invalid walk-in filter.");
    if (options) {
        options->kind = kind;
        return list(search, status, "walkin", options);
    }
    std::vector<Member> out;
    for (const auto& m : list(search, status, "walkin"))
        if (kind == "regular" ? m.regular() : kind == "new" ? !m.regular() : true) out.push_back(m);
    return out;
}

Member MemberService::get(long long id) {
    auto m = members_.findById(id);
    if (!m) throw notFound("Member not found.");
    return *m;
}

// Shared by create and update. A missing "photo" keeps the current one.
Member MemberService::readFields(const Json& body, const Member& existing) {
    validate::textFields(body, {"full_name", "phone", "email", "notes", "status", "photo", "id_type", "id_number"});
    Member m = existing;
    m.fullName = validate::text(body, "full_name", "Full name", 120);
    m.phone = validate::phone(body, "phone", "Contact number", true);
    m.email = validate::text(body, "email", "Email address", 120, false);
    if (!m.email.empty() && (m.email.find('@') == std::string::npos || m.email.find(' ') != std::string::npos))
        throw badRequest("Email address does not look right.");
    m.notes = validate::text(body, "notes", "Notes", 500, false);

    m.status = body.at("status").str(existing.status.empty() ? "active" : existing.status);
    if (m.status != "active" && m.status != "inactive") throw badRequest("Invalid member status.");

    // The number is given by the system and never typed in; an edit keeps the number the record has.
    if (m.memberNo.empty()) m.memberNo = members_.nextNumber();

    if (body.has("photo")) {
        m.photo = util::trim(body.at("photo").str());
        if (!uploads::pathOk(m.photo)) throw badRequest("Invalid image path.");
    }
    readIdFields(body, m);
    return m;
}

// Every customer, member or walk-in, must show an ID. (The older LTAP/LTO/firearm-license columns stay in the
// database untouched; the gun info is now required per firearm, see RentalService::addEquipment.)
void MemberService::readIdFields(const Json& body, Member& m) {
    static const char* kIdTypes[] = {"National ID (PhilSys)", "PhilHealth", "Pag-IBIG", "Driver's License",
                                     "Passport", "UMID / SSS", "Voter's ID", "Other"};
    m.idType = body.at("id_type").str(m.idType);
    bool known = false;
    for (const char* t : kIdTypes)
        if (m.idType == t) known = true;
    if (!known) throw badRequest("Choose the ID presented.");
    m.idNumber = validate::text(body, "id_number", "ID number", 40);
}

Member MemberService::createWalkin(const Json& body) {
    Member blank;
    blank.customerType = "walkin";
    blank.regularFlag = body.at("regular").boolean(false);
    Member m = readFields(body, blank);
    return get(members_.insert(m, util::nowTimestamp()));
}

Member MemberService::create(long long actorId, const Json& body) {
    Member m = readFields(body, Member());
    return get(members_.registerMember(m, actorId, util::nowTimestamp()));
}

Member MemberService::update(long long id, const Json& body) {
    Member m = readFields(body, get(id));
    members_.update(m, util::nowTimestamp());
    return get(id);
}

// kind: "member" or "regular" (a walk-in who is a regular customer, or a former member).
// The record, its history, its equipment and its number stay; only the type changes.
// A customer is never moved back to "new walk-in", and a member who becomes regular again needs a reason,
// which is kept with the person who did it.
Member MemberService::changeType(long long id, const std::string& kind, long long actorId, const std::string& reasonIn) {
    Member m = get(id);
    const std::string now = util::nowTimestamp();
    if (kind == "member") {
        if (m.customerType == "member") throw conflict("This customer is already a member.");
        members_.activateMembership(m, actorId, now);
    } else if (kind == "regular") {
        if (m.customerType == "walkin" && m.regular()) throw conflict("This customer is already a regular customer.");
        if (m.customerType == "member") {
            const std::string reason = util::trim(reasonIn);
            if (reason.size() < 3) throw badRequest("Give the reason why this member becomes a regular customer.");
            if (reason.size() > 200) throw badRequest("The reason must be 200 characters or fewer.");
            members_.endMembership(id, m.memberNo, reason, actorId, now);
        } else {
            members_.setType(id, "walkin", m.memberNo, true, now);
        }
    } else if (kind == "walkin") {
        throw conflict(m.customerType == "walkin" && !m.regular() ? "This customer is already a new walk-in."
                                                                  : "A regular customer or member cannot go back to a new walk-in.");
    } else {
        throw badRequest("Unknown customer type.");
    }
    return get(id);
}
void MemberService::remove(long long id, long long actorId) {
    get(id);
    if (members_.saleCount(id) > 0)
        throw conflict("This member has transactions, so the record must be kept. Set the member to inactive instead.");
    members_.remove(id, actorId);
}

std::vector<Sale> MemberService::transactions(long long memberId) {
    get(memberId);
    SaleFilter f;
    f.memberId = memberId;
    return sales_.list(f);
}

std::vector<MemberProductUse> MemberService::productsUsed(long long memberId) {
    get(memberId);
    return members_.productsUsed(memberId);
}
