#include "MemberRepository.h"

#include <cstdio>
#include <algorithm>

#include "RecycleBin.h"

namespace {

Member memberFrom(const Row& r) {
    Member m;
    m.id = r.i64("id");
    m.memberNo = r.str("member_no");
    m.fullName = r.str("full_name");
    m.phone = r.str("phone");
    m.email = r.str("email");
    m.photo = r.str("photo");
    m.notes = r.str("notes");
    m.status = r.str("status");
    m.createdAt = r.str("created_at");
    m.updatedAt = r.str("updated_at");
    m.transactionCount = r.i64("transaction_count");
    m.spentCents = r.cents("spent");
    m.customerType = r.str("customer_type");
    m.idType = r.str("id_type");
    m.idNumber = r.str("id_number");
    m.hasIdNumber = r.i64("has_id") != 0;
    m.ltapNo = r.str("ltap_no");
    m.ltoNo = r.str("lto_no");
    m.firearmValidity = r.str("firearm_validity");
    m.firearmLicenseNo = r.str("firearm_license_no");
    m.regularFlag = r.i64("regular_flag") != 0;
    return m;
}

const std::string completedCount = "(SELECT COUNT(*) FROM sales s WHERE s.member_id = m.id AND s.status = 'completed')";
const std::string completedSpend = "(SELECT COALESCE(SUM(s.total_amount), 0) FROM sales s WHERE s.member_id = m.id AND s.status = 'completed')";
const std::string kMemberSelect =
    "SELECT m.id, m.member_no, m.full_name, m.phone, m.email, m.photo, m.notes, m.status, m.created_at, m.updated_at, "
    "m.customer_type, m.id_type, m.id_number, m.ltap_no, m.lto_no, m.firearm_validity, m.firearm_license_no, m.regular_flag, "
    + completedCount + " AS transaction_count, " + completedSpend + " AS spent FROM members m ";

}  // namespace

std::vector<Member> MemberRepository::list(const std::string& search, const std::string& status, const std::string& type,
                                           CustomerList* options) {
    std::string sql = "WHERE 1 = 1 ";
    Params p;
    if (!type.empty()) {
        sql += "AND m.customer_type = ? ";
        p.push_back(type);
    }
    if (!search.empty()) {
        sql += "AND (m.full_name LIKE ? OR m.member_no LIKE ? OR m.phone LIKE ?) ";
        std::string like = "%" + search + "%";
        for (int i = 0; i < 3; ++i) p.push_back(like);
    }
    if (!status.empty()) {
        sql += "AND m.status = ? ";
        p.push_back(status);
    }
    std::string select = kMemberSelect;
    if (options) {
        select = "SELECT m.id, m.member_no, m.full_name, m.phone, m.photo, m.status, m.created_at, "
                 "m.customer_type, m.regular_flag, CASE WHEN COALESCE(m.id_number,'') <> '' THEN 1 ELSE 0 END AS has_id";
        const bool totals = options->view == CustomerView::ManagerSummary;
        if (totals || type == "walkin") {
            select += ", " + completedCount + " AS transaction_count";
        } else if (type.empty()) {
            // Staff only need the count to classify walk-ins on the All tab.
            select += ", CASE WHEN m.customer_type = 'walkin' THEN " + completedCount +
                      " ELSE 0 END AS transaction_count";
        }
        if (totals) select += ", " + completedSpend + " AS spent";
        select += " FROM members m ";
        // Apply regular/new classification before counting and paging.
        if (options->kind != "all") {
            sql += options->kind == "new" ? "AND NOT " : "AND ";
            sql += "(m.regular_flag <> 0 OR " + completedCount + " >= ?) ";
            p.push_back(Member::kRegularAfter);
        }
        if (options->size) {
            options->total = db_.scalarInt("SELECT COUNT(*) AS v FROM members m " + sql, p);
            const auto last = 1 + std::max(0LL, options->total - 1) / options->size;
            options->page = std::min(options->page, last);
        }
    }
    sql = select + sql + "ORDER BY m.full_name, m.id";
    if (options && options->size) {
        // Only validated integers are formatted (MariaDB LIMIT requires numeric syntax).
        sql += " LIMIT " + std::to_string(options->size) + " OFFSET " +
               std::to_string((options->page - 1) * options->size);
    }
    std::vector<Member> out;
    for (const auto& r : db_.query(sql, p)) out.push_back(memberFrom(r));
    return out;
}

std::optional<Member> MemberRepository::findById(long long id) {
    auto rows = db_.query(std::string(kMemberSelect) + "WHERE m.id = ?", {id});
    if (rows.empty()) return std::nullopt;
    return memberFrom(rows.front());
}

bool MemberRepository::numberTaken(const std::string& memberNo, long long exceptId) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM members WHERE LOWER(member_no) = LOWER(?) AND id <> ?",
                         {memberNo, exceptId}) > 0;
}

// CUS-00001, CUS-00002, ... one format for every customer, whatever the type. Skips numbers already used.
std::string MemberRepository::nextNumber() {
    long long n = db_.scalarInt("SELECT COUNT(*) AS v FROM members") + 1;
    for (;; ++n) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "CUS-%05lld", n);
        if (!numberTaken(buf, 0)) return buf;
    }
}
long long MemberRepository::insert(const Member& m, const std::string& now) {
    db_.execute(
        "INSERT INTO members (member_no, full_name, phone, email, photo, notes, status, created_at, updated_at, "
        "customer_type, id_type, id_number, ltap_no, lto_no, firearm_validity, firearm_license_no, regular_flag) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
        {m.memberNo, m.fullName, m.phone, m.email, m.photo, m.notes, m.status, now, now, m.customerType, m.idType,
         m.idNumber, m.ltapNo, m.ltoNo, m.firearmValidity, m.firearmLicenseNo, static_cast<long long>(m.regularFlag)});
    return db_.lastInsertId();
}

void MemberRepository::update(const Member& m, const std::string& now) {
    db_.execute(
        "UPDATE members SET member_no = ?, full_name = ?, phone = ?, email = ?, photo = ?, notes = ?, status = ?, "
        "updated_at = ?, id_type = ?, id_number = ?, ltap_no = ?, lto_no = ?, firearm_validity = ?, "
        "firearm_license_no = ? WHERE id = ?",
        {m.memberNo, m.fullName, m.phone, m.email, m.photo, m.notes, m.status, now, m.idType, m.idNumber, m.ltapNo,
         m.ltoNo, m.firearmValidity, m.firearmLicenseNo, m.id});
}

void MemberRepository::setType(long long id, const std::string& customerType, const std::string& memberNo, bool regular, const std::string& now) {
    db_.execute("UPDATE members SET customer_type = ?, member_no = ?, regular_flag = ?, updated_at = ? WHERE id = ?",
                {customerType, memberNo, static_cast<long long>(regular), now, id});
}

long long MemberRepository::registerMember(const Member& m, long long actorId, const std::string& now) {
    DbTransaction tx(db_);
    auto id = insert(m, now);
    logTypeChange(id, "new", "member", "", actorId, now);
    tx.commit();
    return id;
}

void MemberRepository::activateMembership(const Member& m, long long actorId, const std::string& now) {
    DbTransaction tx(db_);
    setType(m.id, "member", m.memberNo, false, now);
    logTypeChange(m.id, m.regular() ? "regular" : "walkin", "member", "", actorId, now);
    tx.commit();
}

std::vector<MembershipEvent> MemberRepository::membershipHistory(long long id) {
    // Older records can start with a termination. Never infer a missing start date.
    std::vector<MembershipEvent> events;
    bool previouslyEnded = false;
    for (const auto& row : db_.query(
             "SELECT l.from_type, l.to_type, l.changed_at, l.changed_by, l.reason, u.full_name "
             "FROM customer_type_log l LEFT JOIN users u ON u.id = l.changed_by "
             "WHERE l.member_id = ? ORDER BY l.id", {id})) {
        std::string event;
        if (row.str("to_type") == "member")
            event = previouslyEnded ? "reactivated" : "activated";
        else if (row.str("from_type") == "member") {
            event = "terminated";
            previouslyEnded = true;
        } else continue;
        events.push_back({event, row.str("changed_at"), row.str("full_name"), row.str("reason"), row.i64("changed_by")});
    }
    return events;
}

void MemberRepository::endMembership(long long id, const std::string& memberNo, const std::string& reason,
                                      long long actorId, const std::string& now) {
    DbTransaction tx(db_);
    setType(id, "walkin", memberNo, true, now);
    logTypeChange(id, "member", "regular", reason, actorId, now);
    tx.commit();
}

void MemberRepository::logTypeChange(long long memberId, const std::string& from, const std::string& to,
                                      const std::string& reason, long long actorId, const std::string& now) {
    db_.execute("INSERT INTO customer_type_log (member_id, from_type, to_type, reason, changed_by, changed_at) "
                "VALUES (?, ?, ?, ?, ?, ?)",
                {memberId, from, to, reason, actorId, now});
}

void MemberRepository::remove(long long id, long long actorId) {
    DbTransaction tx(db_);
    RecycleBin(db_).keep("member", id, actorId);
    db_.execute("DELETE FROM members WHERE id = ?", {id});
    tx.commit();
}

long long MemberRepository::saleCount(long long id) {
    return db_.scalarInt("SELECT COUNT(*) AS v FROM sales WHERE member_id = ?", {id});
}

std::vector<MemberProductUse> MemberRepository::productsUsed(long long memberId) {
    std::vector<MemberProductUse> out;
    for (const auto& r : db_.query(
             "SELECT i.product_id, i.product_sku, i.product_name, SUM(i.quantity) AS qty, SUM(i.subtotal) AS spent, "
             "COUNT(DISTINCT s.id) AS times_bought, MAX(s.created_at) AS last_used "
             "FROM sale_items i JOIN sales s ON s.id = i.sale_id "
             "WHERE s.member_id = ? AND s.status = 'completed' "
             "GROUP BY i.product_id, i.product_sku, i.product_name ORDER BY last_used DESC, i.product_name",
             {memberId})) {
        MemberProductUse u;
        u.productId = r.i64("product_id");
        u.sku = r.str("product_sku");
        u.name = r.str("product_name");
        u.quantity = r.i64("qty");
        u.spentCents = r.cents("spent");
        u.timesBought = r.i64("times_bought");
        u.lastUsed = r.str("last_used");
        out.push_back(u);
    }
    return out;
}
