# KeygenSDK 新增 `renewMachineFile` 改动文档

> 用途：订阅许可的「离线机器文件 TTL 到期 → 联网复核并续期」。
> 已在工作区副本 + 真实服务器验证通过（见第 4 节）。按下面 4 个文件照改即可，改动最小、可整段复制。
> 对应的 C API 名是 `KeygenSDK_Client_Renew`。

---

## 1. 变更概述

- 新增 `Client::renewMachineFile()`（C++）+ `KeygenSDK_Client_Renew`（C ABI）。
- 它做的事：用**已持久化的 license key + 机器指纹 + machineId** 走一遍
  `validate-key`（带 fingerprint scope，能抓住到期/暂停/撤销）→ 通过后对**现有机器**重新
  `check-out` 一份机器文件（续 TTL）→ 写回 DPAPI 状态。
- **license key 始终留在 SDK 内部**，不暴露给调用方，也就不会进调用方的日志。

前提：机器必须已在服务器上激活过（本地有有效状态）。若服务器端机器被删，check-out 会失败
（返回 `ActivationFailed`），调用方应转为「重新激活」。

---

## 2. 文件改动（4 个）

### 2.1 `include/KeygenSDK/Client.h`

在 `deactivate()` 声明之后、`loadLocalLicense()` 声明之前，加一行：

```cpp
            [[nodiscard]] Result renewMachineFile();
```

即：

```cpp
            [[nodiscard]] Result verifyOffline();
            [[nodiscard]] Result deactivate();
            [[nodiscard]] Result renewMachineFile();   // ← 新增
            [[nodiscard]] Result loadLocalLicense();
```

### 2.2 `src/Client.cpp`

在 `Client::deactivate()` 实现的结尾（`return Result::successResult("Machine deactivation succeeded.");` 的 `}` 之后）、
`std::string Client::exportMachineFile() const` 之前，插入下面整个函数：

```cpp
    Result Client::renewMachineFile() {
        if (!impl_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Client is not initialized.");
        }

        if (!validConfig(impl_->config_)) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "host must use HTTPS, accountId must be set, and timeout must be positive.");
        }

        if (!impl_->hasLocalLicense) {
            const Result loadResult = loadLocalLicense();
            if (!loadResult.ok) {
                return loadResult;
            }
        }

        if (!impl_->hasLocalLicense) {
            return Result::failure(
                ErrorCode::LocalStateNotFound,
                "No local license state is available. Activate first.");
        }

        std::string fingerprint;

        const Result fingerprintResult =
            MachineIdentity::fingerprint(fingerprint);

        if (!fingerprintResult.ok) {
            return fingerprintResult;
        }

        // Re-validate online (with the fingerprint scope) so expiry / suspension /
        // revocation are caught here; this also refreshes the license expiry.
        const auto validation =
            validateLicense(
                *impl_->httpClient_,
                impl_->config_,
                impl_->licenseKey,
                fingerprint);

        if (!validation.result.ok) {
            return validation.result;
        }

        // Check out a fresh machine file against the existing machine, renewing the
        // machine-file TTL. If the machine was deleted server-side this fails with
        // ActivationFailed and the caller should prompt for re-activation.
        const auto checkout =
            checkoutMachineFile(
                *impl_->httpClient_,
                impl_->config_,
                impl_->licenseKey,
                impl_->machineId);

        if (!checkout.result.ok) {
            return checkout.result;
        }

        impl_->machineFile = checkout.machineFile;
        impl_->machineFileExpiry.clear();
        impl_->licenseExpiry_ = validation.licenseExpiry;

        if (!impl_->localStore_) {
            return Result::failure(
                ErrorCode::InvalidConfiguration,
                "Local license store is not configured.");
        }

        const LocalLicenseState state =
            makeLocalLicenseState(
                impl_->licenseId,
                impl_->licenseKey,
                impl_->machineId,
                impl_->machineFingerprint,
                impl_->machineFile);

        const Result saveResult =
            impl_->localStore_->save(state);

        if (!saveResult.ok) {
            return saveResult;
        }

        return Result::successResult(
            "Machine file renewed successfully.");
    }
```

### 2.3 `include/KeygenSDK/keygensdk_c.h`

在 `KeygenSDK_Client_Deactivate` 声明之后加：

```cpp
/* Re-validates the stored license and checks out a fresh machine file for the existing
 * machine (renews the machine-file TTL). Requires an existing local license. */
KEYGENSDK_C_API void KeygenSDK_Client_Renew(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out);
```

### 2.4 `src/CApi.cpp`

在 `KeygenSDK_Client_Deactivate` 实现的结尾（`callGuarded(out, [&] { return client->client.deactivate(); });` 的 `}` 之后）加：

```cpp
void KeygenSDK_Client_Renew(
    KeygenSDK_Client* client,
    KeygenSDK_Result* out) {

    if (!out) {
        return;
    }
    clearResult(out);

    if (!client) {
        setError(out, KEYGENSDK_ERROR_INVALID_CONFIGURATION, "client is null");
        return;
    }

    callGuarded(out, [&] { return client->client.renewMachineFile(); });
}
```

---

## 3. 验证结果（真实服务器）

测试程序流程 `activate → renew → verifyOffline → deactivate`：

```
[1] activate:       ok=1 err=0(none)  msg=Machine activation succeeded.
[2] renew:          ok=1 err=0(none)  msg=Machine file renewed successfully.
[3] verifyOffline:  ok=1 err=0(none)  msg=Offline machine file verification succeeded.
                    licenseId=5260220b-37db-4854-b546-7fce28ce0f43
                    expiry=2026-12-30T05:30:39.174Z
                    machine_file_expiry=2027-01-01T14:11:16.232Z
[4] deactivate:     ok=1 err=0(none)  msg=Machine deactivation succeeded.
```

要点：

- `renew` 后 `verifyOffline` 用**新**机器文件仍验签通过，说明 check-out 续期正确；
- `machine_file_expiry` 更新为新 TTL（`2027-01-01…`），license 到期仍是 `2026-12-30`。

---

## 4. 建议顺手补（可选，不影响功能）

1. **测试**（`tests/test_c_api.cpp`）：加一条「无状态时 Renew 返回 `LOCAL_STATE_NOT_FOUND`」的用例，形式可仿照
   现成的 `testCApiImportMachineFileWithoutState`。
2. **CHANGELOG**：加 `## [1.2.0]`（或 `1.1.1`）条目，`### Added` 写 `Client::renewMachineFile()` 与
   `KeygenSDK_Client_Renew`。
3. **README**：C API 函数表在 `KeygenSDK_Client_Deactivate` 之后加一行：

   | `KeygenSDK_Client_Renew(client, out)` | Re-validates the stored license and renews the machine-file TTL. |

---

## 5. 语义边界（调用方要知道）

- `renew` **必须联网**；纯离线场景继续走 `verifyOffline`。
- `renew` 依赖服务器上机器仍存在；若机器被删（如后台手动删除），会返回 `ActivationFailed`，
  调用方应引导用户「重新输入激活码激活」。
- `renew` 会更新本地 DPAPI 状态里的 `machineFile`，并刷新内存中的 `licenseExpiry`。
