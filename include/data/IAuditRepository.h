#pragma once

#include <vector>

#include "domain/AuditEntry.h"

class IAuditRepository
{
public:
    virtual ~IAuditRepository() = default;
    virtual void add(const AuditEntry& entry) = 0;
    virtual std::vector<AuditEntry> listRecent(int limit) = 0;
};
