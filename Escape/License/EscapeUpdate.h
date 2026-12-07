#pragma once

#include <string>

namespace EscapeUpdate {

    // 一次「检查更新」的结果。
    struct UpdateInfo {
        std::wstring version;         // 新版本号（如 "1.8.0"）
        std::wstring name;            // 发布名
        std::wstring filename;        // artifact 文件名（如 Escape-Setup.exe）
        std::wstring description;     // 更新说明
        unsigned long long filesize;  // 字节
    };

    enum class Status {
        UpToDate,        // 已是最新版本
        UpdateAvailable, // 有更新（info 已填充）
        Downloaded,      // 已下载并校验成功
        NetworkError,    // 无法连接服务器
        ServerError,     // 服务器错误
        ConfigError,     // 配置错误
        DownloadFailed,  // 下载失败
        WriteFailed,     // 写入失败
        VerifyFailed,    // 校验失败（签名/校验和不符）
        Cancelled,       // 已取消
        InternalError    // 内部错误
    };

    // 下载进度回调：percent 0-100，user 为透传参数。
    using ProgressCallback = void (*)(int percent, void* user);

    // 在线检查更新（Keygen Distribute，OPEN 分发）。成功填 info。
    Status CheckForUpdate(UpdateInfo& info);

    // 最近一次检查到的更新信息（供 UI 展示/下载使用）。
    const UpdateInfo& LastUpdate();

    // 下载并校验更新到 destPath（成功时已通过 Ed25519ph 签名 + SHA-512 校验）。
    Status DownloadUpdate(
        const UpdateInfo& info,
        const std::wstring& destPath,
        ProgressCallback onProgress = nullptr,
        void* user = nullptr);

    // 取消进行中的下载（DownloadUpdate 是同步的，此函数供取消标志位使用）。
    void CancelDownload();

    // 是否有下载在进行。
    bool IsDownloading();

    // 状态 → 中文文案。
    std::wstring Describe(Status status);

} // namespace EscapeUpdate
