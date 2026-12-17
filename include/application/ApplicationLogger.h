#pragma once

#include <filesystem>
#include <mutex>
#include <cstddef>
#include <string>
#include <vector>

class ApplicationLogger
{
public:
    explicit ApplicationLogger(std::filesystem::path logPath);

    void write(const std::string& event);
    std::filesystem::path logPath() const;
    std::vector<std::string> recentErrors(std::size_t limit);

private:
    void rotate();

    std::filesystem::path m_logPath;
    std::mutex m_mutex;
};
