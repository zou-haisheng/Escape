# KeygenSDK 问题清单（整理自 Escape 接入联调）

> 面向 SDK 仓库 `zou-haisheng/KeygenSDK` 当前 HEAD `c1ea870`（v1.0.4）。
> 已在你本地 `C:\Users\19697\Documents\KeygenSDK\KeygenSDK` 核对过。
> 带 ✅ 的是已在工作区副本 `D:\Project\Escape\third_party\KeygenSDK-src` 里改好并用真实服务器验证过的，可直接对照。

---

## P0 · 会直接阻断「strict 许可」激活（必须修）

**现象**：对 `strict=true` 的许可（你的订阅许可就是这样），`validateOnline` / `activate` 都返回 `invalid_license`。

**根因**：Keygen 的 `validate-key` 对 strict 许可要求带 `meta.scope.fingerprint`；SDK 原版不发 scope：

| 请求 | 服务器返回 |
|---|---|
| 不带 scope | `FINGERPRINT_SCOPE_REQUIRED` |
| 带 scope（未激活） | `NO_MACHINE` |

SDK 把这两个 code 都当成了错误（`NO_MACHINE` 在错误分支里、`FINGERPRINT_SCOPE_REQUIRED` 落到兜底），于是 `activate()` 第一步就失败。

**修法（`src/Client.cpp`，4 处，均已验证 ✅）**：

1. `mapValidationCode()`：
   - 把 `NO_MACHINE` 从「机器相关错误」那一组里拿掉；
   - 补两个映射：

   ```cpp
   if (code == "FINGERPRINT_SCOPE_REQUIRED") {
       errorCode = ErrorCode::InvalidLicense;
       return "License requires machine activation (fingerprint scope).";
   }
   if (code == "FINGERPRINT_SCOPE_MISMATCH") {
       errorCode = ErrorCode::InvalidLicense;
       return "License is already activated on another machine.";
   }
   ```

2. `validateLicense()`：
   - 签名加 `const std::string& fingerprint`；
   - 请求体在 `fingerprint` 非空时加 `"scope": {"fingerprint": ...}`；
   - 在解析出 `meta.code == "NO_MACHINE"` 时，**提前返回成功**（并从 `data.id` 取 licenseId），把它当作「许可有效、待激活」而不是错误。

3. `validateOnline()`：先算指纹（best-effort，失败传空），传给 `validateLicense`。

4. `activate()`：把指纹计算**移到** `validateLicense` 之前，并把指纹传进去（原代码是在验证之后才算）。

**验证**（真实服务器 `https://license.staredium.online`）：

```
activate:   ok=1 err=none  msg=Machine activation succeeded.
hasLocalLicense=1
exportMachineFile required=3722
deactivate: ok=1 err=none  msg=Machine deactivation succeeded.
```

---

## P1 · 集成时建议一并修（不修会埋坑）

### 1. `licenseExpiry()` 语义错位（会误导 UI）

`Client::licenseExpiry()` 现在返回的是**机器文件**的 `meta.expiry`（TTL 到期），不是**许可证**到期。
对订阅许可，UI 显示它会变成「离线文件 X 天后到期」，而不是「订阅 Y 月 Z 日到期」。

validate-key 响应里其实已经有真实的 `data.attributes.expiry`（比如这次的 `2026-12-30T05:30:39.174Z`）。
建议：

- 把机器文件到期改名为 `machineFileExpiry()`；
- 新增真正的 `licenseExpiry()`，在 `validateLicense`/`activate` 成功时从 `data.attributes.expiry` 填充。

### 2. `KeygenSDK_Client_Create` 成功时不重置 `*out_error`

`out_error` 只在失败分支赋值；成功时调用方如果复用一个变量，会读到上一次残留的错误码。
建议成功路径显式 `*out_error = KEYGENSDK_ERROR_NONE;`。

### 3. `Create` 签名是 breaking change，版本号没跟上

v1.0.2 → v1.0.3 把 `Create(config)` 改成了 `Create(config, out_error)`（C 无默认参数，旧调用点直接编译失败）。
按语义化版本应发 **1.1.0**，或保留一个兼容宏 `KeygenSDK_Client_Create_Compat(cfg)`。

---

## P2 · 质量 / 健壮性（可排期修）

### 4. `ExportMachineFile` 返回 `0` 有二义性

`0` 同时表示「还没检出机器文件」和「出错/空 client」，调用方无法区分。可加一个 `KeygenSDK_Result*` 出参，或至少区分「no file」与「error」。

### 5. `testCApiCreateChinesePath` 只断言非 NULL

`Create(&cfg)` 非空只能证明没崩溃，证明不了 UTF-8→宽字符真的转换对了（转错也可能非空）。
建议暴露 `KeygenSDK_Client_GetLocalLicensePath(char*, size)` 做往返断言，或把状态落到一个真实中文目录再断言文件存在。

### 6. 测试用 `assert`，Release 下全失效；CI 卡住根因之一

`assert` 在 `NDEBUG`（Release）下被编译掉，`ctest -C Release` 会「静默全过」。
之前 GitHub Action 卡住，就是 Debug 断言失败后进程不退出、CTest 一直等超时。
建议：`add_test(... )` 加 `set_tests_properties(... TIMEOUT 60)`；测试内部用会 `abort()`/返回非 0 的检查宏，而不是裸 `assert`。

### 7. CHANGELOG 条目与实际 tag 对不上

`1.0.1` 条目写了「C API 桥 + C API 测试」，`1.0.2` 条目写了「`out_error` 参数」——实际这些都落在 `1.0.3`。拿 tag diff 比对会对不上，建议修正。

---

## P3 · 顺手项 / 产品注意点

### 8. `activate()` 在「本地状态丢失但服务器仍有机器」时无法恢复

场景：用户重装系统（MachineGuid 变）或本地 DPAPI 文件被删，但 Keygen 服务器上这台机器还在（`maxMachines=1`）。
此时重新 `activate` 会撞 `TOO_MANY_MACHINES` / `FINGERPRINT_SCOPE_MISMATCH`，用户只能找客服手动删机器。
这是产品层面的换机体验问题：要么 SDK 提供一个「用 licenseKey 先查已绑机器、提示解绑」的辅助接口，要么在 Keygen 策略/客服流程上兜底。不算纯 SDK bug，但接入 Escape 时要考虑。

### 9. `src/Client.cpp` 有非 936 代码页字符（C4819 警告）

在中文系统上编译会报 `warning C4819`。建议把源码统一存成 **UTF-8 带 BOM**，或在 CMake 加 `/utf-8` 编译选项，消除歧义。

### 10. 异常信息被丢弃（可调试性）

`callGuarded` 里 `catch (...)` 只填 `"internal error"`，把 `exception.what()` 丢了。
线上出问题时只能看到笼统错误。可以保留英文 `what()`（转 UTF-8 后放 message）或至少记到 debug 日志。

---

## 附 · 订阅离线边界（产品决策，不是 SDK bug）

离线时 SDK 只能校验**机器文件 TTL**，看不到许可证实时到期。用户断网后最长能用「机器文件 TTL」那么久。
若要求「订阅一到期就停用」，需要：

- 把机器文件 TTL 设短；或
- 开启 Keygen 的 `requireCheckIn`/心跳；或
- 在 Escape 侧做「每 N 天强制联网复核，超期锁功能」。

这条要在 Escape 的 M2 里定，不影响上面 SDK 的修复。
