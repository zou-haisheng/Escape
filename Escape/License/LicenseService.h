#pragma once

#include <string>

// Escape 授权服务：封装 KeygenSDK 的 C ABI（include/KeygenSDK/keygensdk_c.h）。
// 单例，Escape 启动时由 RunInternal 调用 CheckAtStartup() 做授权门禁。
// 安全约定：本模块绝不把激活码写入任何日志。

struct KeygenSDK_Client;

namespace EscapeLicense {

enum class Status {
    Allowed,          // 已激活且校验通过（可离线使用）
    NotActivated,     // 尚未激活
    InvalidLicense,   // 激活码无效
    NeedsRecheck,     // 机器文件 TTL 到期，需联网复核续期
    LicenseExpired,   // 订阅已到期
    LicenseRevoked,   // 授权已被撤销
    LicenseSuspended, // 授权已被暂停
    MachineLimit,     // 机器数达到上限
    ActivationFailed, // 激活失败（如服务器端机器被删）
    NetworkError,     // 联网失败，可稍后重试
    StorageError,     // 本地授权数据损坏/读写失败
    ConfigError,      // SDK 初始化失败
    InternalError,    // 未知错误
};

class LicenseService {
public:
    static LicenseService& Instance();

    // 启动门禁：离线优先。返回当前授权状态。
    Status CheckAtStartup();

    // 用户输入激活码激活（首次或重新激活）。
    Status Activate(const std::wstring& key);

    // 联网复核并续期机器文件 TTL。
    Status Renew();

    // 解除本机绑定。
    Status Deactivate();

    // 本机指纹（hex，用于客服核对 / 离线激活）。
    std::wstring GetMachineFingerprint();

    // 授权信息：许可证 ID、许可证到期、机器文件 TTL 到期。
    void GetLicenseInfo(
        std::wstring& licenseId,
        std::wstring& licenseExpiry,
        std::wstring& machineFileExpiry);

    // 是否包含某个权益码（entitlement code）。
    bool HasEntitlement(const std::wstring& code);

    // 是否为 Pro 版（含 "pro" 权益码；无则为基础版）。
    bool IsPro();

    // 状态 → 用户可读中文文案。
    std::wstring Describe(Status status) const;

    // 是否到了做一次静默联网复核的时间（每 7 天一次，仅已激活时有效）。
    bool ShouldSilentRecheck();

    // 记录本次复核完成时间。
    void MarkRechecked();

    void Shutdown();

private:
    LicenseService() = default;
    ~LicenseService() = default;
    LicenseService(const LicenseService&) = delete;
    LicenseService& operator=(const LicenseService&) = delete;

    bool EnsureClient();
    Status MapError(int sdkError);

    KeygenSDK_Client* client_ = nullptr;
};

} // namespace EscapeLicense
