#pragma once

#include <string>
#include <string_view>

namespace KeygenSDK {

enum class ErrorCode {
    None = 0,
    InvalidConfiguration,
    NetworkError,
    InvalidLicense,
    LocalStateNotFound,
    LocalStorageError,
    LicenseExpired,
    LicenseSuspended,
    LicenseRevoked,
    LicenseOverdue,
    MachineLimitReached,
    ActivationFailed,
    OfflineDataMissing,
    OfflineVerificationFailed,
    InvalidResponse,
    ServerError,
    Unknown,
    NoUpdateAvailable,
    UpdateCancelled,
    UpdateWriteFailed,
    UpdateIntegrityMismatch,
    UpdateSignatureInvalid,
    UpdateVerificationConfigError,
};

constexpr std::string_view toString(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::None: return "none";
    case ErrorCode::InvalidConfiguration: return "invalid_configuration";
    case ErrorCode::NetworkError: return "network_error";
    case ErrorCode::InvalidLicense: return "invalid_license";
    case ErrorCode::LocalStateNotFound: return "local_state_not_found";
    case ErrorCode::LocalStorageError: return "local_storage_error";
    case ErrorCode::LicenseExpired: return "license_expired";
    case ErrorCode::LicenseSuspended: return "license_suspended";
    case ErrorCode::LicenseOverdue: return "license_overdue";
    case ErrorCode::LicenseRevoked: return "license_revoked";
    case ErrorCode::MachineLimitReached: return "machine_limit_reached";
    case ErrorCode::ActivationFailed: return "activation_failed";
    case ErrorCode::OfflineDataMissing: return "offline_data_missing";
    case ErrorCode::OfflineVerificationFailed: return "offline_verification_failed";
    case ErrorCode::InvalidResponse: return "invalid_response";
    case ErrorCode::ServerError: return "server_error";
    case ErrorCode::Unknown: return "unknown";
    case ErrorCode::NoUpdateAvailable: return "no_update_available";
    case ErrorCode::UpdateCancelled: return "update_cancelled";
    case ErrorCode::UpdateWriteFailed: return "update_write_failed";
    case ErrorCode::UpdateIntegrityMismatch: return "update_integrity_mismatch";
    case ErrorCode::UpdateSignatureInvalid: return "update_signature_invalid";
    case ErrorCode::UpdateVerificationConfigError: return "update_verification_config_error";
    }
    return "unknown";
}

struct Result {
    bool ok{false};
    ErrorCode error{ErrorCode::Unknown};
    std::string message;

    [[nodiscard]] bool success() const noexcept { return ok; }
    explicit operator bool() const noexcept { return ok; }

    static Result successResult(std::string message = {}) {
        return {true, ErrorCode::None, std::move(message)};
    }

    static Result failure(ErrorCode error, std::string message) {
        return {false, error, std::move(message)};
    }
};

} // namespace KeygenSDK
