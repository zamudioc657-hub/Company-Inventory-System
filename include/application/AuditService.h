#pragma once

#include <optional>
#include <string>
#include <vector>

#include "data/IAuditRepository.h"
#include "domain/AuditEntry.h"

namespace json { struct Value; }

class AuditService
{
public:
    explicit AuditService(IAuditRepository& repository);

    void recordAction(int actorUserId, const std::string& action,
                      const json::Value& request,
                      const std::string& resultJson);
    std::vector<AuditEntry> listRecent(int limit);

private:
    IAuditRepository& m_repository;
};
