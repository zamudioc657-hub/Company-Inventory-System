#include "application/ApplicationLogger.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include <windows.h>

namespace
{
    constexpr std::uintmax_t kMaximumLogBytes = 2 * 1024 * 1024;
    constexpr int kRetainedLogFiles = 3;

    std::string timestamp()
    {
        const std::time_t now = std::chrono::system_clock::to_time_t(
            std::chrono::system_clock::now());
        std::tm localTime{};
        localtime_s(&localTime, &now);
        std::ostringstream result;
        result << std::put_time(&localTime, "%Y-%m-%d %H:%M:%S");
        return result.str();
    }

    void reportLogFailure(const std::filesystem::path& path,
                          const wchar_t* reason)
    {
        const std::wstring message =
            L"Company Inventory System could not write application log " +
            path.wstring() + L": " + reason + L"\n";
        OutputDebugStringW(message.c_str());
    }
}

ApplicationLogger::ApplicationLogger(std::filesystem::path logPath)
    : m_logPath(std::move(logPath))
{
}

void ApplicationLogger::rotate()
{
    std::error_code error;
    if (!std::filesystem::exists(m_logPath, error))
    {
        if (error)
            reportLogFailure(m_logPath, L"could not inspect the current log file");
        return;
    }
    const auto size = std::filesystem::file_size(m_logPath, error);
    if (error)
    {
        reportLogFailure(m_logPath, L"could not inspect the current log size");
        return;
    }
    if (size < kMaximumLogBytes)
        return;

    const std::filesystem::path oldest =
        m_logPath.wstring() + L"." + std::to_wstring(kRetainedLogFiles);
    std::filesystem::remove(oldest, error);
    if (error)
    {
        reportLogFailure(m_logPath, L"could not remove the oldest rotated log");
        return;
    }

    for (int index = kRetainedLogFiles - 1; index >= 1; --index)
    {
        const auto source = m_logPath.wstring() + L"." +
                            std::to_wstring(index);
        const auto destination = m_logPath.wstring() + L"." +
                                 std::to_wstring(index + 1);
        if (std::filesystem::exists(source, error) && !error)
        {
            std::filesystem::rename(source, destination, error);
            if (error)
            {
                reportLogFailure(m_logPath, L"rotation failed");
                return;
            }
        }
        error.clear();
    }

    std::filesystem::rename(m_logPath, m_logPath.wstring() + L".1", error);
    if (error)
        reportLogFailure(m_logPath, L"rotation failed");
}

void ApplicationLogger::write(const std::string& event)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::error_code error;
    std::filesystem::create_directories(m_logPath.parent_path(), error);
    if (error)
    {
        reportLogFailure(m_logPath, L"could not create the log directory");
        return;
    }

    rotate();
    std::ofstream output(m_logPath, std::ios::binary | std::ios::app);
    if (!output)
    {
        reportLogFailure(m_logPath, L"could not open the log file");
        return;
    }
    output << timestamp() << " " << event << '\n';
    output.flush();
    if (!output)
        reportLogFailure(m_logPath, L"could not write the log file");
}

std::filesystem::path ApplicationLogger::logPath() const
{
    return m_logPath;
}

std::vector<std::string> ApplicationLogger::recentErrors(std::size_t limit)
{
    if (limit == 0)
        return {};
    limit = std::min<std::size_t>(limit, 50);

    std::lock_guard<std::mutex> lock(m_mutex);
    std::ifstream input(m_logPath, std::ios::binary);
    if (!input)
    {
        std::error_code error;
        if (!std::filesystem::exists(m_logPath, error) && !error)
            return {};
        throw std::runtime_error("Could not read the application log.");
    }

    std::vector<std::string> errors;
    std::string line;
    while (std::getline(input, line))
    {
        if (line.find("action_failed action=") != std::string::npos ||
            line.find("audit_write_failed action=") != std::string::npos)
        {
            errors.push_back(line);
            if (errors.size() > limit)
                errors.erase(errors.begin());
        }
    }
    if (input.bad())
        throw std::runtime_error("Could not read the application log.");
    std::reverse(errors.begin(), errors.end());
    return errors;
}
