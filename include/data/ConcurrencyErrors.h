#pragma once

#include "data/RepositoryErrors.h"

// Call first when translating a database error. These codes mean another
// user's transaction got in the way: the caller's transaction is rolled back
// and the request can safely be repeated.
inline void throwIfConcurrencyConflict(int errorCode)
{
    switch (errorCode)
    {
        case 1020: // ER_CHECKREAD: row changed since this transaction read it
        case 1205: // ER_LOCK_WAIT_TIMEOUT
        case 1213: // ER_LOCK_DEADLOCK
            throw ConstraintViolation(
                "Another user was updating the same record. Nothing was "
                "saved; please try again.");
        default:
            return;
    }
}
