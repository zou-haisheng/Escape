#include "stdafx.h"

#include "LicenseService.h"

#include "KeygenSDK/keygensdk_c.h"

#include <windows.h>

#include <cstdlib>
#include <cstring>
#include <ctime>

namespace EscapeLicense {

namespace {

// 编译期配置：Keygen 账户与 Ed25519 公钥。
// 公钥用于 verifyOffline 的离线验签；key 永远不在此出现。
constexpr const char* kHost = "https://license.staredium.online";
constexpr const char* kAccountId = "bb25cffe-d6c4-471d-95d3-75e6a6e536f2";
constexpr const char* kPublicKey =
    "6fd9350f5572d57d60c1ae0030cfc8bf1106b79352d847d85a45cc6bfcfc3804";

std::wstring Utf8ToWide(const char* u) {
    if (!u || !*u) {
        return {};
    }
    const int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, nullptr, 0);
    if (n <= 0) {
        return {};
    }
    std::wstring w(static_cast<size_t>(n) - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, u, -1, &w[0], n);
    return w;
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) {
        return {};
    }
    const int n =
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) {
        return {};
    }
    std::string s(static_cast<size_t>(n) - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}

// 本地授权状态路径：%LOCALAPPDATA%\Escape\license.dat（DPAPI 按用户加密）。
std::wstring BuildLicensePath() {
    wchar_t buf[MAX_PATH] = { 0 };
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring dir =
        (n > 0 && n < MAX_PATH) ? std::wstring(buf) : std::wstring(L"C:\\Users\\Public");
    dir += L"\\Escape";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\license.dat";
    return dir;
}

// 静默复核的时间戳文件：与 license.dat 同目录。
constexpr int kRecheckIntervalSeconds = 7 * 24 * 3600;

std::wstring BuildRecheckPath() {
    wchar_t buf[MAX_PATH] = { 0 };
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring dir =
        (n > 0 && n < MAX_PATH) ? std::wstring(buf) : std::wstring(L"C:\\Users\\Public");
    dir += L"\\Escape";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\.lastrecheck";
    return dir;
}

long long ReadRecheckTime() {
    const std::wstring p = BuildRecheckPath();
    const HANDLE h =
        CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    char buf[64] = { 0 };
    DWORD read = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &read, nullptr);
    CloseHandle(h);
    return std::strtoll(buf, nullptr, 10);
}

void WriteRecheckTime(long long t) {
    const std::wstring p = BuildRecheckPath();
    const HANDLE h =
        CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    const std::string s = std::to_string(t);
    DWORD written = 0;
    WriteFile(h, s.c_str(), static_cast<DWORD>(s.size()), &written, nullptr);
    CloseHandle(h);
}

} // namespace

LicenseService& LicenseService::Instance() {
    static LicenseService instance;
    return instance;
}

bool LicenseService::EnsureClient() {
    if (client_) {
        return true;
    }

    KeygenSDK_Config cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    cfg.host = kHost;
    cfg.account_id = kAccountId;
    cfg.account_public_key = kPublicKey;
    cfg.timeout_seconds = 30;

    const std::string pathUtf8 = WideToUtf8(BuildLicensePath());
    cfg.local_license_path = pathUtf8.c_str();

    KeygenSDK_ErrorCode err = KEYGENSDK_ERROR_NONE;
    client_ = KeygenSDK_Client_Create(&cfg, &err);
    if (!client_) {
        OutputDebugStringW(
            (std::wstring(L"[EscapeLicense] client create failed, code=") +
             std::to_wstring(static_cast<int>(err))).c_str());
        return false;
    }
    return true;
}

Status LicenseService::CheckAtStartup() {
    if (!EnsureClient()) {
        return Status::ConfigError;
    }

    KeygenSDK_Result r;
    KeygenSDK_Client_LoadLocalLicense(client_, &r);

    if (!KeygenSDK_Client_HasLocalLicense(client_)) {
        return Status::NotActivated;
    }

    KeygenSDK_Client_VerifyOffline(client_, &r);
    if (r.ok) {
        return Status::Allowed;
    }

    // 离线校验失败，按错误细分。
    switch (r.error) {
    case KEYGENSDK_ERROR_LICENSE_EXPIRED:
        // 机器文件 TTL 到期 → 需联网复核续期。
        return Status::NeedsRecheck;
    case KEYGENSDK_ERROR_OFFLINE_DATA_MISSING:
    case KEYGENSDK_ERROR_LOCAL_STATE_NOT_FOUND:
        return Status::NotActivated;
    case KEYGENSDK_ERROR_OFFLINE_VERIFICATION_FAILED:
        return Status::StorageError;
    default:
        return MapError(static_cast<int>(r.error));
    }
}

Status LicenseService::Activate(const std::wstring& key) {
    if (!EnsureClient()) {
        return Status::ConfigError;
    }

    const std::string keyUtf8 = WideToUtf8(key);
    KeygenSDK_Result r;
    KeygenSDK_Client_Activate(client_, keyUtf8.c_str(), &r);
    if (r.ok) {
        return Status::Allowed;
    }
    return MapError(static_cast<int>(r.error));
}

Status LicenseService::Renew() {
    if (!EnsureClient()) {
        return Status::ConfigError;
    }

    KeygenSDK_Result r;
    KeygenSDK_Client_Renew(client_, &r);
    if (r.ok) {
        return Status::Allowed;
    }
    return MapError(static_cast<int>(r.error));
}

Status LicenseService::Deactivate() {
    if (!EnsureClient()) {
        return Status::ConfigError;
    }

    KeygenSDK_Result r;
    KeygenSDK_Client_Deactivate(client_, &r);
    if (r.ok) {
        return Status::NotActivated;
    }
    return MapError(static_cast<int>(r.error));
}

std::wstring LicenseService::GetMachineFingerprint() {
    char buf[128] = { 0 };
    if (KeygenSDK_MachineFingerprint(buf, sizeof(buf)) == KEYGENSDK_ERROR_NONE) {
        return Utf8ToWide(buf);
    }
    return {};
}

void LicenseService::GetLicenseInfo(
    std::wstring& licenseId,
    std::wstring& licenseExpiry,
    std::wstring& machineFileExpiry) {

    licenseId.clear();
    licenseExpiry.clear();
    machineFileExpiry.clear();

    if (!client_) {
        return;
    }

    KeygenSDK_LicenseInfo info;
    KeygenSDK_Client_GetLicenseInfo(client_, &info);
    licenseId = Utf8ToWide(info.license_id);
    licenseExpiry = Utf8ToWide(info.expiry);
    machineFileExpiry = Utf8ToWide(info.machine_file_expiry);
}

Status LicenseService::MapError(int sdkError) {
    switch (static_cast<KeygenSDK_ErrorCode>(sdkError)) {
    case KEYGENSDK_ERROR_INVALID_CONFIGURATION:
        return Status::ConfigError;
    case KEYGENSDK_ERROR_NETWORK:
    case KEYGENSDK_ERROR_SERVER:
        return Status::NetworkError;
    case KEYGENSDK_ERROR_INVALID_LICENSE:
        return Status::InvalidLicense;
    case KEYGENSDK_ERROR_LICENSE_EXPIRED:
        return Status::LicenseExpired;
    case KEYGENSDK_ERROR_LICENSE_SUSPENDED:
        return Status::LicenseSuspended;
    case KEYGENSDK_ERROR_LICENSE_REVOKED:
        return Status::LicenseRevoked;
    case KEYGENSDK_ERROR_LICENSE_OVERDUE:
        return Status::NeedsRecheck;
    case KEYGENSDK_ERROR_MACHINE_LIMIT_REACHED:
        return Status::MachineLimit;
    case KEYGENSDK_ERROR_ACTIVATION_FAILED:
        return Status::ActivationFailed;
    case KEYGENSDK_ERROR_LOCAL_STATE_NOT_FOUND:
    case KEYGENSDK_ERROR_OFFLINE_DATA_MISSING:
        return Status::NotActivated;
    case KEYGENSDK_ERROR_LOCAL_STORAGE:
    case KEYGENSDK_ERROR_OFFLINE_VERIFICATION_FAILED:
        return Status::StorageError;
    default:
        return Status::InternalError;
    }
}

std::wstring LicenseService::Describe(Status status) const {
    switch (status) {
    case Status::Allowed:
        return L"已授权";
    case Status::NotActivated:
        return L"尚未激活，请输入激活码激活后使用。";
    case Status::InvalidLicense:
        return L"激活码无效，请检查后重试。";
    case Status::NeedsRecheck:
        return L"授权需要联网复核，请连接网络后重试。";
    case Status::LicenseExpired:
        return L"订阅已到期，请续费后重新激活。";
    case Status::LicenseRevoked:
        return L"授权已被撤销。";
    case Status::LicenseSuspended:
        return L"授权已被暂停。";
    case Status::MachineLimit:
        return L"激活码已达机器数量上限（可能已在其它电脑使用）。";
    case Status::ActivationFailed:
        return L"激活失败，请重试或联系客服。";
    case Status::NetworkError:
        return L"网络连接失败，请检查网络后重试。";
    case Status::StorageError:
        return L"本地授权数据异常，请重新激活。";
    case Status::ConfigError:
        return L"授权模块初始化失败。";
    default:
        return L"发生未知错误。";
    }
}

bool LicenseService::ShouldSilentRecheck() {
    if (!client_ || !KeygenSDK_Client_HasLocalLicense(client_)) {
        return false;
    }
    const long long now = static_cast<long long>(std::time(nullptr));
    return (now - ReadRecheckTime()) >= kRecheckIntervalSeconds;
}

void LicenseService::MarkRechecked() {
    WriteRecheckTime(static_cast<long long>(std::time(nullptr)));
}

bool LicenseService::HasEntitlement(const std::wstring& code) {
    if (!client_ || !KeygenSDK_Client_HasLocalLicense(client_)) {
        return false;
    }
    const std::string codeUtf8 = WideToUtf8(code);
    return KeygenSDK_Client_HasEntitlement(client_, codeUtf8.c_str()) != 0;
}

bool LicenseService::IsPro() {
    return HasEntitlement(L"pro");
}

void LicenseService::Shutdown() {
    if (client_) {
        KeygenSDK_Client_Destroy(client_);
        client_ = nullptr;
    }
}

} // namespace EscapeLicense
