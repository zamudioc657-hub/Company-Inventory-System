#pragma once

#include <stdexcept>
#include <string>

// Errors that carry an HTTP status so the controllers can answer properly
// without every service knowing about HTTP.
class AppError : public std::runtime_error {
public:
    AppError(int status, const std::string& message)
        : std::runtime_error(message), status_(status) {}
    int status() const { return status_; }

private:
    int status_;
};

// A rejected credential check is a security event even when the API returns 400.
class CredentialError : public AppError {
public:
    explicit CredentialError(const std::string& message) : AppError(400, message) {}
};

class IncorrectPin : public CredentialError {
public:
    using CredentialError::CredentialError;
};

inline AppError badRequest(const std::string& m) { return AppError(400, m); }
inline AppError unauthorized(const std::string& m) { return AppError(401, m); }
inline AppError forbidden(const std::string& m) { return AppError(403, m); }
inline AppError notFound(const std::string& m) { return AppError(404, m); }
inline AppError conflict(const std::string& m) { return AppError(409, m); }
