#pragma once

#include <string>
#include <vector>

#include "../core/Json.h"
#include "../repositories/MemberRepository.h"
#include "../repositories/SaleRepository.h"

class MemberService {
public:
    MemberService(MemberRepository& members, SaleRepository& sales) : members_(members), sales_(sales) {}

    std::vector<Member> list(const std::string& search, const std::string& status, const std::string& type = "member",
                             CustomerList* options = nullptr);
    // walk-ins split by whether they are regulars yet; kind: "all", "new" or "regular"
    std::vector<Member> walkins(const std::string& search, const std::string& status, const std::string& kind,
                                CustomerList* options = nullptr);
    Member get(long long id);
    Member create(long long actorId, const Json& body);
    Member createWalkin(const Json& body);  // needs a presented ID
    Member update(long long id, const Json& body);
    // Moves a customer to "member" or "regular" (same record, history and number); never back to a new walk-in.
    // A member becoming regular needs `reason`. Who may do it is checked by the caller.
    Member changeType(long long id, const std::string& kind, long long actorId, const std::string& reason = "");
    void remove(long long id, long long actorId = 0);  // only members without any transaction; others are set to inactive instead

    // Transactions and products used. Rentals come with 4.3 and are not part of this yet.
    std::vector<Sale> transactions(long long memberId);
    std::vector<MemberProductUse> productsUsed(long long memberId);

private:
    Member readFields(const Json& body, const Member& existing);
    void readIdFields(const Json& body, Member& m);

    MemberRepository& members_;
    SaleRepository& sales_;
};
