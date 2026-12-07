#include "stdafx.h"
#include "EscapeUpdate.h"

#include "AppPublic.h"
#include "KeygenSDK/keygensdk_c.h"

#include <windows.h>

namespace EscapeUpdate {
namespace {

    // Keygen Distribute（OPEN 分发）配置。
    constexpr const char* kHost = "https://license.staredium.online";
    constexpr const char* kAccountId = "bb25cffe-d6c4-471d-95d3-75e6a6e536f2";
    constexpr const char* kProductId = "975505b6-80d3-460b-b2a7-a27f7f07f121";
    constexpr const char* kPublicKey = "dabdf1d46475a98116a9f715a79508f143a334912fb6f92f849bf00645e93ab9";
    constexpr const char* kChannel = "stable";
    constexpr const char* kPlatform = "windows";
    constexpr const char* kArch = "x86";

    // 最近一次检查到的完整 release（含 artifact 签名/校验和，供下载与校验使用）。
    KeygenSDK_ReleaseInfo g_release = {};
    UpdateInfo g_lastInfo = {};

    LONG g_cancel = 0;
    bool g_downloading = false;

    ProgressCallback g_onProgress = nullptr;
    void* g_progressUser = nullptr;

    std::wstring Utf8ToWide(const char* u) {
        if (!u || !*u) {
            return L"";
        }
        const int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, nullptr, 0);
        if (n <= 0) {
            return L"";
        }
        std::wstring w(static_cast<size_t>(n) - 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, u, -1, &w[0], n);
        return w;
    }

    std::string WideToUtf8(const std::wstring& w) {
        if (w.empty()) {
            return "";
        }
        const int n = WideCharToMultiByte(
            CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
            nullptr, 0, nullptr, nullptr);
        if (n <= 0) {
            return "";
        }
        std::string s(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
            &s[0], n, nullptr, nullptr);
        return s;
    }

    KeygenSDK_UpdateClient* CreateUpdateClient() {
        KeygenSDK_UpdateConfig cfg = {};
        cfg.host = kHost;
        cfg.account_id = kAccountId;
        cfg.product_id = kProductId;
        cfg.current_version = CURRENT_VERSION;
        cfg.channel = kChannel;
        cfg.platform = kPlatform;
        cfg.arch = kArch;
        cfg.public_key = kPublicKey;
        cfg.timeout_seconds = 30;
        return KeygenSDK_UpdateClient_Create(&cfg, nullptr);
    }

    void ProgressBridge(const KeygenSDK_DownloadProgress* p, void*) {
        if (g_onProgress && p) {
            int percent = 0;
            if (p->total_bytes > 0) {
                percent = static_cast<int>(p->downloaded_bytes * 100 / p->total_bytes);
                if (percent > 100) {
                    percent = 100;
                }
            }
            g_onProgress(percent, g_progressUser);
        }
    }

} // namespace

Status CheckForUpdate(UpdateInfo& info) {
    info = UpdateInfo{};

    KeygenSDK_UpdateClient* client = CreateUpdateClient();
    if (!client) {
        return Status::ConfigError;
    }

    g_release = {};
    KeygenSDK_Result result;
    KeygenSDK_UpdateClient_CheckForUpdate(client, &g_release, &result);
    KeygenSDK_UpdateClient_Destroy(client);

    if (result.ok) {
        info.version = Utf8ToWide(g_release.version);
        info.name = Utf8ToWide(g_release.name);
        info.filename = Utf8ToWide(g_release.artifact_filename);
        info.description = Utf8ToWide(g_release.description);
        info.filesize = g_release.artifact_filesize;
        g_lastInfo = info;
        return Status::UpdateAvailable;
    }

    switch (static_cast<KeygenSDK_ErrorCode>(result.error)) {
    case KEYGENSDK_ERROR_NO_UPDATE_AVAILABLE:
        return Status::UpToDate;
    case KEYGENSDK_ERROR_NETWORK:
        return Status::NetworkError;
    case KEYGENSDK_ERROR_SERVER:
        return Status::ServerError;
    case KEYGENSDK_ERROR_INVALID_CONFIGURATION:
        return Status::ConfigError;
    default:
        return Status::InternalError;
    }
}

Status DownloadUpdate(
    const UpdateInfo& info,
    const std::wstring& destPath,
    ProgressCallback onProgress,
    void* user) {

    if (destPath.empty() || g_release.artifact_id[0] == '\0') {
        return Status::ConfigError;
    }

    KeygenSDK_UpdateClient* client = CreateUpdateClient();
    if (!client) {
        return Status::ConfigError;
    }

    InterlockedExchange(&g_cancel, 0);
    g_downloading = true;
    g_onProgress = onProgress;
    g_progressUser = user;

    const std::string destUtf8 = WideToUtf8(destPath);

    KeygenSDK_Result result;
    KeygenSDK_UpdateClient_DownloadUpdate(
        client,
        &g_release,
        destUtf8.c_str(),
        ProgressBridge,
        nullptr,
        (const int*)&g_cancel,
        &result);

    g_downloading = false;
    g_onProgress = nullptr;
    g_progressUser = nullptr;

    if (!result.ok) {
        KeygenSDK_UpdateClient_Destroy(client);
        switch (static_cast<KeygenSDK_ErrorCode>(result.error)) {
        case KEYGENSDK_ERROR_UPDATE_CANCELLED:
            return Status::Cancelled;
        case KEYGENSDK_ERROR_UPDATE_WRITE_FAILED:
            return Status::WriteFailed;
        case KEYGENSDK_ERROR_NETWORK:
            return Status::DownloadFailed;
        case KEYGENSDK_ERROR_SERVER:
            return Status::ServerError;
        default:
            return Status::InternalError;
        }
    }

    // 校验完整性（SHA-512）与真实性（Ed25519ph）。
    KeygenSDK_Result verify;
    KeygenSDK_UpdateClient_VerifyArtifact(
        client, destUtf8.c_str(), &g_release, &verify);
    KeygenSDK_UpdateClient_Destroy(client);

    if (!verify.ok) {
        return Status::VerifyFailed;
    }
    return Status::Downloaded;
}

const UpdateInfo& LastUpdate() {
    return g_lastInfo;
}

void CancelDownload() {
    InterlockedExchange(&g_cancel, 1);
}

bool IsDownloading() {
    return g_downloading;
}

std::wstring Describe(Status status) {
    switch (status) {
    case Status::UpToDate:        return L"已是最新版本。";
    case Status::UpdateAvailable: return L"发现新版本。";
    case Status::Downloaded:      return L"更新已下载并校验通过。";
    case Status::NetworkError:    return L"无法连接更新服务器，请检查网络后重试。";
    case Status::ServerError:     return L"更新服务器出错，请稍后重试。";
    case Status::ConfigError:     return L"更新配置错误。";
    case Status::DownloadFailed:  return L"更新下载失败。";
    case Status::WriteFailed:     return L"更新写入失败。";
    case Status::VerifyFailed:    return L"更新校验失败（文件可能被篡改）。";
    case Status::Cancelled:       return L"更新已取消。";
    default:                      return L"发生未知错误。";
    }
}

} // namespace EscapeUpdate
