#pragma once

#include "domain/SystemHealth.h"

class IDatabaseHealthRepository
{
public:
    virtual ~IDatabaseHealthRepository() = default;
    virtual SystemHealth check() = 0;
};
