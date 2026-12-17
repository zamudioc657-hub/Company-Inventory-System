#pragma once

#include <cstdint>
#include <string>

struct BackupInfo
{
    std::string fileName;
    std::uint64_t sizeBytes{};
    std::string createdAt;
};
