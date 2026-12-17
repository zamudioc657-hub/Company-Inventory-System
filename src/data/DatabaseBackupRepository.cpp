#define NOMINMAX
#include "data/DatabaseBackupRepository.h"

#include <windows.h>
#include <sddl.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <exception>
#include <iomanip>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "data/DatabaseConnection.h"

namespace
{
    constexpr int kRetentionCount = 10;
    std::string backupHeader(const std::string& databaseName)
    {
        static constexpr char hex[] = "0123456789abcdef";
        std::string nameHex;
        nameHex.reserve(databaseName.size() * 2);
        for (const unsigned char ch : databaseName)
        {
            nameHex += hex[ch >> 4];
            nameHex += hex[ch & 0x0f];
        }
        return "-- Company Inventory System logical backup; database-utf8-hex=" +
               nameHex + "\r\n";
    }

    std::wstring environmentValue(const wchar_t* name)
    {
        const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
        if (size == 0)
            return {};
        std::wstring value(size, L'\0');
        const DWORD copied =
            GetEnvironmentVariableW(name, value.data(), size);
        if (copied == 0 || copied >= size)
            throw std::runtime_error(
                "Could not read a required environment variable.");
        value.resize(copied);
        return value;
    }

    std::wstring utf8ToWide(const std::string& value)
    {
        if (value.empty())
            return {};
        const int length = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
            static_cast<int>(value.size()), nullptr, 0);
        if (length <= 0)
            throw std::runtime_error(
                "Database settings contain invalid UTF-8 text.");
        std::wstring result(static_cast<size_t>(length), L'\0');
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                static_cast<int>(value.size()), result.data(),
                                length) != length)
            throw std::runtime_error(
                "Could not convert database settings for the backup tool.");
        return result;
    }

    std::string quoteOptionValue(const std::string& value)
    {
        std::string result = "\"";
        for (const char ch : value)
        {
            if (ch == '\r' || ch == '\n' || ch == '\0')
                throw std::runtime_error(
                    "Database settings cannot contain line breaks.");
            if (ch == '\\' || ch == '"')
                result += '\\';
            result += ch;
        }
        return result + "\"";
    }

    std::wstring quoteArgument(const std::wstring& argument)
    {
        std::wstring result = L"\"";
        size_t slashes = 0;
        for (const wchar_t ch : argument)
        {
            if (ch == L'\\')
            {
                ++slashes;
                continue;
            }
            if (ch == L'"')
            {
                result.append(slashes * 2 + 1, L'\\');
                result += L'"';
            }
            else
            {
                result.append(slashes, L'\\');
                result += ch;
            }
            slashes = 0;
        }
        result.append(slashes * 2, L'\\');
        result += L'"';
        return result;
    }

    std::filesystem::path backupDirectory()
    {
        std::wstring configured =
            environmentValue(L"INVENTORY_BACKUP_DIR");
        if (!configured.empty())
        {
            const std::filesystem::path directory(configured);
            if (!directory.is_absolute())
                throw std::runtime_error(
                    "INVENTORY_BACKUP_DIR must be an absolute path.");
            return directory;
        }

        const std::wstring localAppData =
            environmentValue(L"LOCALAPPDATA");
        if (localAppData.empty())
            throw std::runtime_error(
                "LOCALAPPDATA is not available; set INVENTORY_BACKUP_DIR.");
        return std::filesystem::path(localAppData) /
               L"Company Inventory System" / L"Backups";
    }

    void securelyRemoveOptionsFile(const std::wstring& path);

    std::filesystem::path requiredTool(const wchar_t* variableName,
                                       const char* settingName)
    {
        const std::wstring configured = environmentValue(variableName);
        if (configured.empty())
            throw std::runtime_error(
                "Set MARIADB_DUMP_EXE and MARIADB_CLIENT_EXE to the full "
                "paths of the MariaDB client utilities.");
        const std::filesystem::path path(configured);
        if (!path.is_absolute() || !std::filesystem::is_regular_file(path))
            throw std::runtime_error(
                std::string("The configured MariaDB client utility does not "
                            "exist: ") +
                settingName);
        return path;
    }

    std::filesystem::path newBackupPath(const std::filesystem::path& directory)
    {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        static std::atomic<unsigned long long> sequence{0};
        std::wostringstream name;
        name << L"inventory_db_" << std::setfill(L'0')
             << std::setw(4) << now.wYear
             << std::setw(2) << now.wMonth
             << std::setw(2) << now.wDay << L"_"
             << std::setw(2) << now.wHour
             << std::setw(2) << now.wMinute
             << std::setw(2) << now.wSecond << L"_"
             << GetCurrentProcessId() << L"_"
             << GetTickCount64() << L"_"
             << sequence.fetch_add(1) << L".sql";
        return directory / name.str();
    }

    bool isBackupFileName(const std::string& fileName)
    {
        static const std::regex pattern(
            R"(^inventory_db_[0-9]{8}_[0-9]{6}_[0-9]+_[0-9]+_[0-9]+\.sql$)");
        return std::regex_match(fileName, pattern);
    }

    std::wstring makeOptionsFile(const DatabaseConfig& config,
                                 const std::filesystem::path& directory)
    {
        static std::atomic<unsigned long long> sequence{0};
        const auto path =
            directory /
            (L".mariadb-client-" + std::to_wstring(GetCurrentProcessId()) +
             L"-" + std::to_wstring(GetTickCount64()) + L"-" +
             std::to_wstring(sequence.fetch_add(1)) + L".cnf");
        std::string contents =
            "[client]\r\nhost=" + quoteOptionValue(config.host) +
            "\r\nport=" + std::to_string(config.port) +
            "\r\nuser=" + quoteOptionValue(config.user) +
            "\r\npassword=" + quoteOptionValue(config.password) +
            "\r\ndefault-character-set=utf8mb4\r\n";

        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        {
            SecureZeroMemory(contents.data(), contents.size());
            throw std::runtime_error(
                "Could not secure the temporary database credentials file.");
        }
        DWORD tokenBytes = 0;
        GetTokenInformation(token, TokenUser, nullptr, 0, &tokenBytes);
        std::vector<unsigned char> tokenData(tokenBytes);
        const BOOL tokenRead =
            tokenBytes > 0 &&
            GetTokenInformation(token, TokenUser, tokenData.data(),
                                tokenBytes, &tokenBytes);
        CloseHandle(token);
        if (!tokenRead)
        {
            SecureZeroMemory(contents.data(), contents.size());
            throw std::runtime_error(
                "Could not secure the temporary database credentials file.");
        }

        LPWSTR userSid = nullptr;
        if (!ConvertSidToStringSidW(
                reinterpret_cast<TOKEN_USER*>(tokenData.data())->User.Sid,
                &userSid))
        {
            SecureZeroMemory(contents.data(), contents.size());
            throw std::runtime_error(
                "Could not secure the temporary database credentials file.");
        }
        const std::wstring sddl =
            std::wstring(L"D:P(A;;FA;;;") + userSid + L")(A;;FA;;;SY)";
        LocalFree(userSid);

        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
        {
            SecureZeroMemory(contents.data(), contents.size());
            throw std::runtime_error(
                "Could not secure the temporary database credentials file.");
        }
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES),
                                     descriptor, FALSE};
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, &security,
                                  CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        LocalFree(descriptor);
        if (file == INVALID_HANDLE_VALUE)
        {
            SecureZeroMemory(contents.data(), contents.size());
            throw std::runtime_error(
                "Could not create a temporary MariaDB credentials file.");
        }

        DWORD written = 0;
        const BOOL success = WriteFile(
            file, contents.data(), static_cast<DWORD>(contents.size()),
            &written, nullptr);
        const BOOL flushed = success && written == contents.size()
                                 ? FlushFileBuffers(file)
                                 : FALSE;
        SecureZeroMemory(contents.data(), contents.size());
        CloseHandle(file);
        if (!flushed)
        {
            securelyRemoveOptionsFile(path.wstring());
            throw std::runtime_error(
                "Could not write temporary MariaDB connection settings.");
        }
        return path.wstring();
    }

    void securelyRemoveOptionsFile(const std::wstring& path)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            throw std::runtime_error(
                "Could not reopen the temporary credentials file for cleanup.");

        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
            size.QuadPart > 1024 * 1024)
        {
            CloseHandle(file);
            throw std::runtime_error(
                "Could not validate the temporary credentials file for cleanup.");
        }

        std::vector<char> zeros(static_cast<size_t>(size.QuadPart), 0);
        DWORD written = 0;
        const BOOL cleared =
            SetFilePointer(file, 0, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
            WriteFile(file, zeros.data(), static_cast<DWORD>(zeros.size()),
                      &written, nullptr) &&
            written == zeros.size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (!cleared || !DeleteFileW(path.c_str()))
            throw std::runtime_error(
                "Could not securely remove the temporary credentials file.");
    }

    struct ScopedHandle
    {
        HANDLE value{INVALID_HANDLE_VALUE};
        ~ScopedHandle()
        {
            if (value != INVALID_HANDLE_VALUE && value != nullptr)
                CloseHandle(value);
        }
    };

    struct ProcessHandles
    {
        PROCESS_INFORMATION process{};
        ~ProcessHandles()
        {
            if (process.hThread)
                CloseHandle(process.hThread);
            if (process.hProcess)
                CloseHandle(process.hProcess);
        }
    };

    DWORD runProcess(const std::filesystem::path& executable,
                     const std::vector<std::wstring>& arguments,
                     const std::filesystem::path* inputFile = nullptr)
    {
        std::wstring command = quoteArgument(executable.wstring());
        for (const std::wstring& argument : arguments)
            command += L" " + quoteArgument(argument);

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(STARTUPINFOW);
        startup.StartupInfo.dwFlags = STARTF_USESHOWWINDOW;
        startup.StartupInfo.wShowWindow = SW_HIDE;

        ScopedHandle input;
        ScopedHandle nullOutput;
        ScopedHandle nullError;
        std::vector<unsigned char> attributeBuffer;
        bool attributesInitialized = false;
        HANDLE inheritedHandles[3]{};
        DWORD creationFlags = CREATE_NO_WINDOW;
        BOOL inheritHandles = FALSE;

        if (inputFile)
        {
            SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr,
                                         TRUE};
            input.value = CreateFileW(inputFile->c_str(), GENERIC_READ,
                                      FILE_SHARE_READ, &security, OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
            nullOutput.value = CreateFileW(
                L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            nullError.value = CreateFileW(
                L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (input.value == INVALID_HANDLE_VALUE ||
                nullOutput.value == INVALID_HANDLE_VALUE ||
                nullError.value == INVALID_HANDLE_VALUE)
                throw std::runtime_error(
                    "Could not prepare the backup file for restore.");

            startup.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
            startup.StartupInfo.hStdInput = input.value;
            startup.StartupInfo.hStdOutput = nullOutput.value;
            startup.StartupInfo.hStdError = nullError.value;

            SIZE_T attributeSize = 0;
            InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeSize);
            attributeBuffer.resize(attributeSize);
            startup.lpAttributeList =
                reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
                    attributeBuffer.data());
            if (!InitializeProcThreadAttributeList(
                    startup.lpAttributeList, 1, 0, &attributeSize))
                throw std::runtime_error(
                    "Could not initialize the restore process.");
            attributesInitialized = true;
            inheritedHandles[0] = input.value;
            inheritedHandles[1] = nullOutput.value;
            inheritedHandles[2] = nullError.value;
            if (!UpdateProcThreadAttribute(
                    startup.lpAttributeList, 0,
                    PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inheritedHandles,
                    sizeof(inheritedHandles), nullptr, nullptr))
                throw std::runtime_error(
                    "Could not restrict restore process handles.");
            startup.StartupInfo.cb = sizeof(startup);
            creationFlags |= EXTENDED_STARTUPINFO_PRESENT;
            inheritHandles = TRUE;
        }

        ProcessHandles handles;
        const BOOL created = CreateProcessW(
            executable.c_str(), command.data(), nullptr, nullptr, inheritHandles,
            creationFlags, nullptr, nullptr, &startup.StartupInfo,
            &handles.process);

        if (attributesInitialized)
            DeleteProcThreadAttributeList(startup.lpAttributeList);
        if (!created)
            throw std::runtime_error(
                "Could not start the configured MariaDB utility.");
        const DWORD wait = WaitForSingleObject(handles.process.hProcess,
                                               2 * 60 * 60 * 1000);
        if (wait != WAIT_OBJECT_0)
        {
            TerminateProcess(handles.process.hProcess, ERROR_TIMEOUT);
            WaitForSingleObject(handles.process.hProcess, 5000);
            throw std::runtime_error(
                "The MariaDB utility timed out and was stopped.");
        }
        DWORD exitCode = 0;
        if (!GetExitCodeProcess(handles.process.hProcess, &exitCode))
            throw std::runtime_error(
                "Could not read the MariaDB utility result.");
        return exitCode;
    }
}

struct DatabaseBackupRepository::Impl
{
    explicit Impl(DatabaseConfig value) : config(std::move(value)) {}
    DatabaseConfig config;
    std::string preserveBackup;
};

DatabaseBackupRepository::DatabaseBackupRepository(DatabaseConfig config)
    : m_impl(new Impl(std::move(config)))
{
}

DatabaseBackupRepository::~DatabaseBackupRepository()
{
    delete m_impl;
}

std::vector<BackupInfo> DatabaseBackupRepository::listBackups()
{
    const std::filesystem::path directory = backupDirectory();
    if (!std::filesystem::exists(directory))
        return {};

    std::vector<BackupInfo> backups;
    for (const auto& entry : std::filesystem::directory_iterator(directory))
    {
        const std::string name = entry.path().filename().string();
        if (entry.is_symlink() || !entry.is_regular_file() ||
            !isBackupFileName(name))
            continue;
        BackupInfo backup;
        backup.fileName = name;
        backup.sizeBytes = entry.file_size();
        backup.createdAt = name.substr(13, 8) + " " +
                           name.substr(22, 2) + ":" +
                           name.substr(24, 2) + ":" +
                           name.substr(26, 2);
        backups.push_back(std::move(backup));
    }
    std::sort(backups.begin(), backups.end(),
              [](const BackupInfo& left, const BackupInfo& right)
              { return left.fileName > right.fileName; });
    return backups;
}

std::string DatabaseBackupRepository::createBackup()
{
    const std::filesystem::path directory = backupDirectory();
    std::filesystem::create_directories(directory);
    const auto dumpTool =
        requiredTool(L"MARIADB_DUMP_EXE", "MARIADB_DUMP_EXE");

    const std::filesystem::path finalPath = newBackupPath(directory);
    const std::filesystem::path bodyPath = finalPath.wstring() + L".body.part";
    const std::filesystem::path assembledPath = finalPath.wstring() + L".part";
    const std::wstring optionsPath =
        makeOptionsFile(m_impl->config, directory);

    bool optionsFileExists = true;
    const auto cleanOptions = [&]
    {
        securelyRemoveOptionsFile(optionsPath);
        optionsFileExists = false;
    };
    try
    {
        const DWORD exitCode = runProcess(
            dumpTool,
            {L"--defaults-extra-file=" + optionsPath,
             L"--single-transaction", L"--quick", L"--routines", L"--events",
             L"--triggers", L"--add-drop-database",
             L"--databases=" + utf8ToWide(m_impl->config.database),
             L"--result-file=" + bodyPath.wstring()});
        cleanOptions();
        if (exitCode != 0)
            throw std::runtime_error(
                "MariaDB dump failed with exit code " +
                std::to_string(exitCode) + ".");

        std::ifstream body(bodyPath, std::ios::binary);
        if (!body || body.peek() == std::ifstream::traits_type::eof())
            throw std::runtime_error(
                "MariaDB dump completed without producing backup data.");
        std::ofstream assembled(assembledPath, std::ios::binary | std::ios::trunc);
        if (!assembled)
            throw std::runtime_error("Could not assemble the backup file.");
        const std::string header = backupHeader(m_impl->config.database);
        assembled.write(header.data(),
                        static_cast<std::streamsize>(header.size()));
        assembled << body.rdbuf();
        assembled.close();
        body.close();
        if (!assembled)
            throw std::runtime_error("Could not finish writing the backup.");

        std::filesystem::remove(bodyPath);
        std::filesystem::rename(assembledPath, finalPath);
    }
    catch (...)
    {
        const std::exception_ptr failure = std::current_exception();
        if (optionsFileExists)
        {
            try
            {
                cleanOptions();
            }
            catch (...)
            {
                throw std::runtime_error(
                    "Backup operation failed and temporary credentials "
                    "could not be securely removed.");
            }
        }
        std::error_code ignored;
        std::filesystem::remove(bodyPath, ignored);
        std::filesystem::remove(assembledPath, ignored);
        std::rethrow_exception(failure);
    }

    const std::vector<BackupInfo> backups = listBackups();
    size_t retained = 0;
    for (const BackupInfo& backup : backups)
    {
        if (backup.fileName == m_impl->preserveBackup)
        {
            ++retained;
            continue;
        }
        if (retained < kRetentionCount)
        {
            ++retained;
            continue;
        }
        std::error_code error;
        const bool removed = std::filesystem::remove(
            directory / std::filesystem::path(backup.fileName), error);
        if (!removed || error)
            throw std::runtime_error(
                "Backup was created, but an older backup could not be removed "
                "to enforce retention.");
    }
    return finalPath.filename().string();
}

void DatabaseBackupRepository::restoreBackup(
    const std::string& fileName, const std::string& confirmation)
{
    if (confirmation != "RESTORE " + m_impl->config.database)
        throw std::runtime_error(
            "Restore confirmation did not match the target database name.");
    if (!isBackupFileName(fileName))
        throw std::runtime_error("The selected backup name is invalid.");

    const std::filesystem::path directory = backupDirectory();
    const std::filesystem::path backupPath =
        directory / std::filesystem::path(fileName);
    if (backupPath.filename().string() != fileName ||
        std::filesystem::is_symlink(backupPath) ||
        !std::filesystem::is_regular_file(backupPath))
        throw std::runtime_error("The selected backup file was not found.");
    {
        std::ifstream input(backupPath, std::ios::binary);
        const std::string expectedHeader =
            backupHeader(m_impl->config.database);
        std::string header(expectedHeader.size(), '\0');
        input.read(header.data(), static_cast<std::streamsize>(header.size()));
        if (!input || header != expectedHeader)
            throw std::runtime_error(
                "The selected file is not a backup for the configured database.");
    }

    const auto clientTool =
        requiredTool(L"MARIADB_CLIENT_EXE", "MARIADB_CLIENT_EXE");
    m_impl->preserveBackup = fileName;
    std::string safetyBackup;
    try
    {
        safetyBackup = createBackup();
    }
    catch (...)
    {
        m_impl->preserveBackup.clear();
        throw;
    }
    m_impl->preserveBackup.clear();
    std::wstring optionsPath;
    try
    {
        optionsPath = makeOptionsFile(m_impl->config, directory);
    }
    catch (const std::exception& error)
    {
        throw std::runtime_error(
            std::string("Restore was not started. A pre-restore backup was "
                        "saved as ") +
            safetyBackup + ". Details: " + error.what());
    }
    bool optionsFileExists = true;
    try
    {
        const DWORD exitCode = runProcess(
            clientTool,
            {L"--defaults-extra-file=" + optionsPath,
             L"--binary-mode=1",
             L"--database=" + utf8ToWide(m_impl->config.database)},
            &backupPath);
        securelyRemoveOptionsFile(optionsPath);
        optionsFileExists = false;
        if (exitCode != 0)
            throw std::runtime_error(
                "MariaDB client exited with code " +
                std::to_string(exitCode) + ".");
    }
    catch (const std::exception& error)
    {
        if (optionsFileExists)
        {
            try
            {
                securelyRemoveOptionsFile(optionsPath);
                optionsFileExists = false;
            }
            catch (...)
            {
                throw std::runtime_error(
                    "Restore operation failed and temporary credentials "
                    "could not be securely removed. The pre-restore backup is " +
                    safetyBackup + ".");
            }
        }
        throw std::runtime_error(
            std::string("Restore did not complete; the database may be "
                        "partially restored. The pre-restore backup is ") +
            safetyBackup + ". Details: " + error.what());
    }
    catch (...)
    {
        if (optionsFileExists)
        {
            try
            {
                securelyRemoveOptionsFile(optionsPath);
                optionsFileExists = false;
            }
            catch (...)
            {
                throw std::runtime_error(
                    "Restore operation failed and temporary credentials "
                    "could not be securely removed. The pre-restore backup is " +
                    safetyBackup + ".");
            }
        }
        throw std::runtime_error(
            "Restore did not complete; the database may be partially "
            "restored. The pre-restore backup is " + safetyBackup + ".");
    }
}
