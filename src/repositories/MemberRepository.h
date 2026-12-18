#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"
#include "../models/Models.h"

struct CustomerList {
    CustomerView view = CustomerView::Summary;
    std::string kind = "all";
    long long page = 1, size = 0, total = 0;  // size zero preserves unpaged API callers
};

struct MembershipEvent {
    std::string event, changedAt, actor, reason;
    long long actorId;
};

class MemberRepository {
public:
    explicit MemberRepository(Database& db) : db_(db) {}

    std::vector<Member> list(const std::string& search, const std::string& status, const std::string& type,
                             CustomerList* options = nullptr);  // type "" = every customer
    std::optional<Member> findById(long long id);
    // Changes what kind of customer this is (member / walkin) with its number; regular only matters for walk-ins.
    void setType(long long id, const std::string& customerType, const std::string& memberNo, bool regular, const std::string& now);
    std::vector<MembershipEvent> membershipHistory(long long id);
    long long registerMember(const Member& m, long long actorId, const std::string& now);
    void activateMembership(const Member& m, long long actorId, const std::string& now);
    // Member -> regular customer, with the reason and the actor recorded in one transaction.
    void endMembership(long long id, const std::string& memberNo, const std::string& reason, long long actorId, const std::string& now);
    void logTypeChange(long long memberId, const std::string& from, const std::string& to, const std::string& reason,
                       long long actorId, const std::string& now);
    bool numberTaken(const std::string& memberNo, long long exceptId);
    std::string nextNumber();
    long long insert(const Member& m, const std::string& now);
    void update(const Member& m, const std::string& now);
    void remove(long long id, long long actorId = 0);
    long long saleCount(long long id);  // every sale, voided ones included

    // What the member bought, per product, over completed transactions only.
    std::vector<MemberProductUse> productsUsed(long long memberId);

private:
    Database& db_;
};
