# Escape 接入 KeygenSDK 激活码 —— 实施方案规划

> 目标：把 [KeygenSDK](https://github.com/zou-haisheng/KeygenSDK)（Keygen.sh / Keygen CE 的 C++20 客户端）接进 Escape，
> 实现「激活码 → 机器绑定 → 离线可用 → 可撤销」的授权体系。
> 本文只做规划，不改代码。带 ❓ 的是需要你拍板的决策点。

---

## 1. 结论先行

推荐路线（成本/收益最平衡）：

```
KeygenSDK 静态库（C++20 编译，已内置 C ABI：keygensdk_c.h + src/CApi.cpp）
        ↓ 纯 C 头文件（C++14 也能 include，无需自建桥接层）
Escape.exe（保持 C++14）
        ↓
LicenseService（新模块：状态机 / 存储 / 错误映射 / 日志脱敏）
        ↓
启动门禁 + 原生激活对话框（IDD_DIALOG_ACTIVATION）
```

三个决定工作量的前提：**用哪套 Keygen 服务**、**买断还是订阅**、**离线容忍多少天**（见第 10 节）。

> **复核更新（2026-11-15）**：SDK 仓库已合入 C ABI 桥（`include/KeygenSDK/keygensdk_c.h`、
> `src/CApi.cpp`、`examples/c_api/main.c`，开关 `-DKEYGENSDK_BUILD_C_API=ON`），
> 我原计划里自建的 `KeygenBridge.lib` **不再需要**，M1 工作量同比下降。
> 但发现一个新的**必踩坑**：Escape 的 x86 配置用的是静态 CRT（`/MT`、`/MTd`），
> 而 CMake 默认 `/MD`，直接链会报 `LNK2038: RuntimeLibrary 不匹配`，必须让 SDK 也用 `/MT`（见第 7 节）。
> 详见新增的第 12 节。

---

## 2. 现状与约束（基于当前代码实况）

| 项 | 现状 | 对方案的影响 |
|---|---|---|
| Escape 编译 | Win32(**x86**)、MSBuild `.vcxproj`、v142 工具集、**未指定 `/std`（默认 C++14）** | SDK 要求 C++20，且用到 `std::string_view`/`std::filesystem`/指定初始化 → **不能直接 include 进 Escape** |
| 构建系统 | MSBuild 工程 + 若干静态库（EscapeUI.lib / EscapeUpdater.lib） | SDK 是 CMake+vcpkg，需要一条产物对接路径（第 7 节） |
| 运行权限 | 已加 `requireAdministrator` 清单 + 运行时提权兜底 | 激活窗口在提权后的进程里跑，DPAPI 仍是「当前用户」作用域，无影响 |
| 便携模式 | 在 U 盘/移动硬盘上运行时，会把自身复制到 `%TEMP%\Escape` 再启动（`App.cpp:65`） | **授权状态路径不能跟着 exe 目录走**，否则每次 `%TEMP%` 变一次就等于未激活 |
| 启动顺序 | `wWinMain → RunInternal`：InitPath/InitArgs/InitSettings → 协议对话框 → 单实例检查 → `CheckAndInstall` → UI | 门禁应插在协议之后、`CheckAndInstall` 之前 |
| 授权现状 | `CheckAppCorrectness()` 恒返回 true（代码被注释）；`APP_FAIL_PIRACY_VERSION` 分支空转 | 正好是预留的坑位，可以改造而不是新造 |
| 配置存储 | `Escape.ini` 明文、用户可改 | **不能作为授权依据**，只存非安全项（如上次复核时间可存 DPAPI 状态里） |
| 日志 | `Logger` 会把格式化参数原样写入 `Escape.log` | 激活码绝不能进日志（含异常路径、崩溃转储） |
| SDK 能力 | `validateOnline` / `activate` / `verifyOffline` / `deactivate` / `loadLocalLicense`；本地态 DPAPI 加密；离线用 Ed25519+AES-256-GCM；机器指纹=SHA256(MachineGuid) | 功能刚好够用；**首次激活必须联网**（机器文件来自服务端） |
| SDK 依赖 | libcurl、nlohmann-json、OpenSSL(Crypto)、Crypt32/bcrypt/advapi32 | x86 静态包需要重新用 `x86-windows-static` 构建（现在 `build-vs-x86/Release` 是空的） |

---

## 3. 授权模型建议（❓ 需确认）

| 决策 | 建议 | 理由 |
|---|---|---|
| 授权形态 | **一次性买断**：license 不设 `expiry`，只限机器数 | 机房工具，用户预期是「买了就能用」；订阅会带来续费/到期客服成本 |
| 机器上限 | **2 台**（含换机缓冲） | 学生家里+机房两台是常见场景；1 台会逼出大量解绑请求 |
| 离线容忍 | Keygen 机器文件 `ttl = 30 天`，另给 7 天宽限 | 机房常常断网/还原卡；但 30 天能保证「撤销」在 1 个月内生效 |
| 撤销/暂停 | 靠「每 7 天一次静默 `validateOnline`」+ 启动时离线校验 | 纯离线无法撤销，必须有周期性在线复核 |
| 试用 | 可选：7 天（本地 DPAPI 记录首次运行时间，**不依赖 ini**） | 试用期是最容易被打穿的环节，如非必要建议先不做 |
| 到期提示 | 提前 7 天在 UI 顶部/设置页提示「需联网复核」 | 避免用户突然被拦在门外 |

状态机（LicenseService 对外只暴露这个）：

```
NotActivated ──activate(key)──> Active(本地态+机器文件)
      ▲                              │
      │                       退出/重启：loadLocalLicense + verifyOffline
      │                              │
      │                     ┌────────┴────────┐
      │                 有效(<ttl)          过期/缺失
      │                     │                 │
      │              每 7 天静默复核      尝试 validateOnline
      │                     │                 │
      │                失败→Active(容忍)   失败→NeedOnline(可宽限)
      │                                  成功→刷新机器文件
      └──── deactivate() ── Expired / Revoked / Suspended / MachineLimit
```

---

## 4. 集成架构

### 4.1 分层与职责

| 层 | 位置 | 职责 | 语言/标准 |
|---|---|---|---|
| SDK | 第三方，独立构建 | 网络、签名、AES、DPAPI、机器指纹 | C++20 |
| **C ABI 桥** | SDK 内置：`include/KeygenSDK/keygensdk_c.h` + `src/CApi.cpp`（`-DKEYGENSDK_BUILD_C_API=ON`） | 已把 `KeygenSDK::Result` 压成 `int ok + 枚举 + char[256] 消息`；C++14 的 Escape 可直接 include 纯 C 头 | 头文件纯 C |
| LicenseService | `Escape/License/`（新增） | 线程/时序、状态机、路径决策、日志脱敏、错误码→中文文案 | C++14 |
| 门禁 | `App.cpp::RunInternal` | 启动时决策：放行 / 弹激活框 / 报错退出 | C++14 |
| UI | `EscapeUI`（现有） | 激活对话框、解绑、授权信息展示 | C++14 |

### 4.2 SDK 现成的 C API（不再自建桥）

```c
/* include/KeygenSDK/keygensdk_c.h —— 纯 C，可直接被 C++14 的 Escape include */
typedef struct KeygenSDK_Config {
    const char* host;                 /* https://... 必填 */
    const char* account_id;           /* 必填 */
    const char* account_public_key;   /* Ed25519 公钥 hex，离线校验必填 */
    long        timeout_seconds;      /* <=0 用默认 15 */
    const char* local_license_path;   /* NULL = SDK 默认路径 */
} KeygenSDK_Config;

typedef struct KeygenSDK_Result {
    int ok;                           /* 0/1 */
    KeygenSDK_ErrorCode error;        /* 与 C++ ErrorCode 数值一一对应 */
    char message[256];                /* 恒以 NUL 结尾，超长会截断 */
} KeygenSDK_Result;

KeygenSDK_Client* KeygenSDK_Client_Create(const KeygenSDK_Config*);
void              KeygenSDK_Client_Destroy(KeygenSDK_Client*);
void KeygenSDK_Client_ValidateOnline   (KeygenSDK_Client*, const char* key, KeygenSDK_Result*);
void KeygenSDK_Client_Activate         (KeygenSDK_Client*, const char* key, KeygenSDK_Result*);
void KeygenSDK_Client_VerifyOffline    (KeygenSDK_Client*, KeygenSDK_Result*);
void KeygenSDK_Client_Deactivate       (KeygenSDK_Client*, KeygenSDK_Result*);
void KeygenSDK_Client_LoadLocalLicense (KeygenSDK_Client*, KeygenSDK_Result*);
int  KeygenSDK_Client_HasLocalLicense  (const KeygenSDK_Client*);
const char* KeygenSDK_ErrorCode_ToString(KeygenSDK_ErrorCode);
```

使用要点（已在源码里确认）：

* `Create` 只在 `config == NULL` 或内存不足时返回 `NULL`；**配置错误要到第一次调用才报**（`KEYGENSDK_ERROR_INVALID_CONFIGURATION`）。
* 所有操作都是**同步阻塞**的（HTTP 超时默认 15 s），调用时 UI 必须禁用按钮 + 显示「正在连接…」。
* `KeygenSDK_ErrorCode` 的数值与 C++ `ErrorCode` 一致（源码里有 `static_assert` 锁死），Escape 侧可以放心直接强转/映射。
* `ErrorCode_ToString` 返回静态存储的英文名，可安全记日志；`message` 是 UTF-8，转 `wchar_t` 时注意 `MultiByteToWideChar`。
* **桥内部无锁**，且 `KeygenSDK_Client` 持有 C++ 对象 —— 不要在多个线程同时调同一句柄。
* 静态库构建时 `KEYGENSDK_C_API_SHARED` **不要**定义（只有当 SDK 编成 DLL 才需要）。

约定：

* 所有函数返回 `0` 成功，非 0 为 `KeygenSDK::ErrorCode` 的整数值（1:1 映射，不丢信息）。
* `KeygenSDK_Client_Create` 由 `LicenseService` 在首次用到时调用一次；`local_license_path` 由 Escape 决定（见 4.3），且**注意编码**（见 12.2 的 P1）。
* 桥内部**不做**任何日志、不弹窗、不存全局字符串（可重入）。

### 4.3 授权状态存哪里（重要）

| 方案 | 结论 |
|---|---|
| exe 同目录 `license.dat` | ❌ 便携模式会跑到 `%TEMP%\Escape`（每次变），U 盘可能只读 |
| `Escape.ini` | ❌ 明文可改，且只适合非安全项 |
| **`%LOCALAPPDATA%\Escape\license.dat`** | ✅ 推荐：DPAPI 按用户加密、路径稳定、与「机器+用户」绑定语义一致 |

> 便携模式跨机器使用时：U 盘插到另一台电脑 → 本地态在对方用户目录里不存在 → 需要重新激活，
> 但 Keygen 侧机器数已满时会返回 `MachineLimitReached`，这正是我们要的「一码一机」效果。

### 4.4 日志脱敏规则

* 激活码只在内存里以 `std::string` 存在，**禁止**传给 `Logger::Log/LogError`。
* 需要记录时只记 `license_id` 前 8 位 + 哈希后 8 位，例如 `lic=3f9a2c1b…`。
* `GenerateCrashInfo`/minidump 前先把 key 所在缓冲区清零（`SecureZeroMemory`）。
* 新增一条硬规则写进 `Logger` 的使用注释，防止以后有人顺手打日志。

---

## 5. 启动流程改造（精确到插入点）

```cpp
// App.cpp::RunInternal()，现有 476 行「协议对话框」之后
if (!appArgInstallMode && !appArgeementArgeed && !RunArgeementDialog())
    return 0;

/* >>> 新增：授权门禁 <<< */
if (!IsLicenseExemptPath()) {                    // 更新器/静默/调试等豁免
    LicenseStatus st = licenseService->CheckAtStartup();
    if (st == LicenseStatus::NotActivated) {
        if (!RunActivationDialog())              // 用户取消/失败
            return APP_FAIL_LICENSE;
        st = licenseService->CheckAtStartup();
    }
    if (!licenseService->IsAllowed(st)) {
        appStartErr = licenseService->Describe(st);   // 中文文案
        return APP_FAIL_LICENSE;
    }
}
```

**必须豁免的入口**（否则更新器/恢复流程会被自己拦死）：

| 参数/模式 | 原因 |
|---|---|
| `-rc <path>` | 更新完成后重启主程序，此时还没法交互 |
| `-install-full` | 便携模式安装流程 |
| `-hidden` / `-h` | 静默模式（由已授权的父进程拉起） |
| `-killst` | 命令行杀进程工具 |
| `-bugreport -bugfile` | 崩溃上报，不能要求授权 |
| `-config` | 高级设置窗口 |
| `-f <src>` | 便携模式转交来源路径 |
| `-r1/-r2/-r3` | 自杀重启/恢复 |

错误码与现有框架对接：

```cpp
// AppPublic.h 增加
#define APP_FAIL_LICENSE  -6        // 与现有 -1..-5 一脉相承

// Escape.cpp::ShowAppStartupFail
else if (rs == APP_FAIL_LICENSE) {
    MessageBox(0, currentApp->GetStartupErr(), L"Escape - 未授权", MB_ICONWARNING);
}
```

> 现有 `APP_FAIL_PIRACY_VERSION`（被改过的 exe）可以保留给 MD5 自校验用，
> 和授权是两件事，不要混在一起。

---

## 6. UI 方案

**第一版用原生对话框**（和「协议」「高级设置」同一套 `DialogBox` 风格，成本最低）：

`IDD_DIALOG_ACTIVATION`（约 300×180 DLU）：

| 控件 | 内容 |
|---|---|
| 静态文本 | 「激活 Escape」+ 一行说明（激活码绑定本机，可解绑换机） |
| `IDC_EDIT_KEY` | 输入框（可粘贴；做去空格、去连字符、转大写） |
| `IDC_STATIC_HWID` | 本机指纹（前 16 位，方便客服核对） |
| `IDC_STATIC_STATUS` | 状态/错误提示（红色，复用 `IDC_STATIC_RED` 风格） |
| `IDC_BTN_ACTIVATE` | 激活（调用 `KeygenSDK_Client_Activate`，期间禁用按钮 + 「正在连接…」） |
| `IDC_BTN_DEACTIVATE` | 解除绑定（仅已激活时可用，二次确认） |
| `IDC_BTN_BUY` | 打开购买页（`ShellExecute`） |
| `IDC_BTN_CLOSE` | 关闭/稍后再说 |

入口三处：

1. 启动门禁：未激活时 `RunActivationDialog()`，成功才继续；
2. 主界面菜单：`MainWindow.html` 加一项「激活/授权信息」→ `EscapeUICommonEntry(5)`；
3. 高级设置：显示授权状态、到期/复核时间、解绑按钮。

Sciter 版本（`ActivationWindow.html`）放到二期，纯美化，不阻塞功能。

---

## 7. 构建集成（C API 自带后只剩两条路，推荐 A）

| 方案 | 做法 | 优点 | 缺点 | 结论 |
|---|---|---|---|---|
| **A 直接链静态库（推荐）** | SDK 用 `-DKEYGENSDK_BUILD_C_API=ON` 编出 x86 静态库；Escape 只 include `keygensdk_c.h`（纯 C）+ 链 `.lib` | 单 exe、无需自写桥接、Escape 保持 C++14 | 静态 curl/openssl 要自己配；**必须 `/MT`** | ✅ |
| B shim DLL | SDK 编成 `KeygenSDK.dll`（`KEYGENSDK_C_API_SHARED`），Escape `LoadLibrary` 延迟加载 | 主工程零链接依赖、SDK 可单独热更 | 多 4 个 DLL（libcurl/libcrypto/z），签名与分发复杂 | 备选 |

A 的具体步骤：

1. vcpkg 装 `x86-windows-static` 的 `curl[schannel]`、`openssl`、`nlohmann-json`
   （curl 用 schannel 后端，OpenSSL 只给 Crypto 用，少一份证书链依赖）。
2. 用 VS 生成器 + `-T v142` + `-A Win32` 配置，且**把 CRT 对齐成 `/MT`**（关键，见下）：

   ```powershell
   cmake -S . -B build-x86-mt -G "Visual Studio 18 2026" -A Win32 -T v142 `
         -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded `
         -DKEYGENSDK_BUILD_C_API=ON `
         -DKEYGENSDK_BUILD_TESTS=OFF -DKEYGENSDK_BUILD_EXAMPLE=OFF
   cmake --build build-x86-mt --config Release
   ```

3. 产出 `KeygenSDK.lib`（静态，已含 `CApi.cpp` 的符号）。
4. `Escape.vcxproj` 的 `Release|Win32`（以及需要的话 `Debug|Win32` 用 `MultiThreadedDebug`）各加：
   * `AdditionalIncludeDirectories` → `<SDK>/include`
   * `AdditionalLibraryDirectories` → vcpkg 的 `lib`
   * `AdditionalDependencies` → `KeygenSDK.lib;libcurl.lib;libcrypto.lib;crypt32.lib;bcrypt.lib;advapi32.lib;ws2_32.lib;…`
5. 体积预估：静态 OpenSSL(Crypto) + curl(schannel) ≈ **+6~9 MB**（Escape.exe 现在 5.4 MB）。
   不可接受就走方案 B。

### ⚠️ 必须注意的 CRT 不匹配（会直接链接失败）

Escape 的 x86 配置用的是**静态 CRT**：

| 配置 | Escape 的 `RuntimeLibrary` | SDK 默认（CMake） | 结果 |
|---|---|---|---|
| `Release|Win32` | `MultiThreaded`（`/MT`） | `/MD` | **LNK2038: RuntimeLibrary 不匹配** |
| `Debug|Win32` | `MultiThreadedDebug`（`/MTd`） | `/MDd` | 同上 |
| `Release|x64` | 未指定 → `/MD` | `/MD` | 一致，无需改 |

所以 x86 的 SDK **必须** `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`（Debug 用 `MultiThreadedDebug`），
否则链接器直接报错。更好的做法是给 SDK 加个 `KEYGENSDK_STATIC_CRT` 选项，见第 12 节。

---

## 8. 安全加固清单

| 项 | 做法 | 优先级 |
|---|---|---|
| 校验位置 | 只在原生代码判断；Sciter JS 里**不要**出现 `licensed == true` 这类可改的开关 | P0 |
| 结果与功能绑定 | 未授权时不解密 `IDR_DLL_HOOKS`、不加载驱动（而不是「先跑再弹窗」） | P1 |
| 防时钟回拨 | DPAPI 状态里记 `last_seen_utc`；系统时间比它早 1 天以上 → 判 `NeedOnline` | P1 |
| 自校验 | 用现有 `MD5Utils` 校验 exe 自身，失败 → `APP_FAIL_PIRACY_VERSION` | P2 |
| 日志/转储 | key 不落盘、崩溃前清零 | P0 |
| 提示 | 客户端校验永远可被 patch；Keygen 的价值在**服务端撤销 + 机器数限制**，别把防破解当唯一防线 | — |

---

## 9. 里程碑与工作量

| 里程碑 | 内容 | 交付物 | 估时 |
|---|---|---|---|
| **M0** | 定模型、开 Keygen 服务、建 policy（机器数/TTL/到期）、拿 accountId + 公钥 | 一份配置清单 + 一枚测试码 | 0.5 天（依赖你） |
| **M1** | x86 静态依赖（`/MT`）+ SDK 静态库（带 C API）+ 命令行自测程序 | `KeygenSDKSmoke.exe`：`Create → Activate → 重开 → LoadLocal → VerifyOffline → Deactivate` 全通 | 0.5~1 天 |
| **M2** | LicenseService + 启动门禁 + 豁免清单 + 日志脱敏 | 无网/无码/过期/撤销 4 种启动行为可复现 | 1 天 |
| **M3** | 激活对话框 + 菜单入口 + 解绑 + 错误文案 | 用户可自助激活/换机 | 1~1.5 天 |
| **M4** | 边界场景回归：时钟回拨、换机超限、离线过期、便携模式（U 盘/`%TEMP%`）、更新器链路、x86/x64 | 回归清单全绿 | 1 天 |
| **M5** | 发布：exe 签名、README 激活说明、客服话术（如何解绑、如何换机） | 发布包 | 0.5 天 |

合计约 **4~5 人日**（不含 M0 的服务端准备；比原计划少 1 天，因为 C ABI 桥不用自己写了）。

---

## 10. 需要你确认的 7 个问题 ❓

1. **Keygen 服务**：用 keygen.sh 云服务，还是自建 Keygen CE（要 PostgreSQL/Rails，运维成本）？host 和 accountId 有了吗？
2. **授权形态**：买断永久，还是订阅到期（license 带 `expiry`）？
3. **机器上限**：1 / 2 / 3 台？允许用户自助「解绑换机」吗（需要联网）？
4. **离线容忍**：机器文件 TTL 多少天（建议 30）？超期后是「必须联网」还是「直接拒绝」？
5. **试用**：要不要？几天？试用期是否限制功能（比如不能开驱动/不能无限时长）？
6. **首次激活无外网**怎么办？机房经常没网 —— 是否需要「离线激活文件」流程（导出请求码 → 你签发 license 文件 → 用户导入）？这会是 M4/M5 的额外工作量，但也可能是**刚需**。
7. **打包形态**：接受 exe 增大 6~9 MB（单文件），还是愿意多带 4 个 DLL？

---

## 11. 备选方案（若不想运维 Keygen CE）

**纯离线签名激活码**（不接服务端）：

* 你本地持 Ed25519 私钥，签发 `{license_id, hwid_hash, issued_at, expiry}` 的紧凑串（Base32，形如 `ESCP-XXXX-XXXX-XXXX`）；
* 客户端只内嵌公钥验签 + 比对 `hwid_hash` + 检查时间；
* 优点：零运维、可离线签发、断网机房友好；
* 缺点：**无法撤销、无法限制机器数、无法统计**，泄露私钥即全线失守。

如果 Escape 的商业模式是「个人小工具，卖码为主」，这个方案的必要性值得认真权衡；
如果要做「可撤销 + 机器数 + 售后可控」，Keygen 这套更合适。**两者也能组合**：
Keygen 管主授权，离线文件管机房无网场景。

---

## 12. KeygenSDK 现状复核（2026-11-15 13:50）

仓库：`zou-haisheng/KeygenSDK`，`HEAD = 94a4738`（tag `v1.0.0`，最后推送 2026-11-15 07:28），
本地 `C:\Users\19697\Documents\KeygenSDK\KeygenSDK` 与远端一致、工作区干净，**没有新提交可拉**。

### 12.1 已具备（相比我 11-14 的规划）

| 文件 | 说明 |
|---|---|
| `include/KeygenSDK/keygensdk_c.h` | 纯 C ABI 头：`KeygenSDK_Config` / `KeygenSDK_Result` / 9 个函数；**C++14 可直接 include** |
| `src/CApi.cpp` | C ABI 实现，内部 `struct KeygenSDK_Client { KeygenSDK::Client client; }` |
| `examples/c_api/main.c` | C 示例目标 `KeygenSDKCApiExample` |
| `CMakeLists.txt` | `option(KEYGENSDK_BUILD_C_API ...)`，条件加入 `src/CApi.cpp`；DLL 模式自动定义 `KEYGENSDK_C_API_SHARED/EXPORTS`；条件安装 C 头 |
| `README(.zh-CN).md` | 新增「C API（可选）」章节 + 函数表 |

设计上做对的点：错误码用 `static_assert` 与 C++ 枚举锁死；`Result.message` 固定 256 字节自行补 NUL；
`Create` 只在 NULL/OOM 时失败；`HasLocalLicense` 是 `const`；`ErrorCode_ToString` 返回静态字面量。

### 12.2 需要修的问题（按优先级）

| 级别 | 问题 | 建议 |
|---|---|---|
| **P0** | **异常会穿越 C 边界**：`ValidateOnline/Activate/VerifyOffline/Deactivate/LoadLocalLicense` 都没有 `try/catch`，SDK 内部一旦抛（`bad_alloc`、nlohmann 解析、`std::filesystem`）就从 `extern "C"` 函数里飞出去 → 真实 C 调用方 UB、C++ 调用方语义不明 | 每个入口包 `try { ... } catch (...) { setError(out, KEYGENSDK_ERROR_UNKNOWN, "internal exception"); }` |
| **P1** | **`local_license_path` 的窄字符串被按 ACP 解释**：MSVC 的 `std::filesystem::path(const char*)` 用系统 ANSI 代码页（简体中文=936），不是 UTF-8；用户目录含中文时路径会乱码 | ① Escape 侧用 `WideCharToMultiByte(CP_ACP, …)` 转换；② 更稳的是给 SDK 加 `const wchar_t* local_license_path_w` 字段 |
| **P1** | **拿不到机器指纹**：客服核对/自助排查没有依据（`MachineIdentity::fingerprint` 没暴露到 C） | 加 `int KeygenSDK_MachineFingerprint(char* buf, int len)`（hex 串） |
| **P1** | **没有机器文件导入/导出**：断网机房「先发码后激活」做不了（`LocalLicenseState.machineFile` 没暴露） | 加 `GetMachineFile` / `SetMachineFile`，配合 `VerifyOffline` 就能实现离线激活流程 |
| **P2** | 没有 license 元数据（licenseId / 到期时间 / 机器数） | 加 `GetLicenseInfo(...)`，UI 才能显示「有效期至」 |
| **P2** | C 句柄无锁，文档未声明线程约束 | 文档写清「单线程使用」或内部加 `std::mutex` |
| **P3** | `message[256]` 用 `strncpy` 截断，可能切在多字节字符中间 | 用 `snprintf` + 保证 UTF-8 边界，或在文档注明允许截断 |
| **P3** | `KEYGENSDK_C_API_SHARED` 只通过 CMake `INTERFACE` 传播；MSBuild 消费者需手动定义 | 文档补一句 |
| 建议 | 没提供静态 CRT 开关 | 加 `option(KEYGENSDK_STATIC_CRT)`，内部设 `CMAKE_MSVC_RUNTIME_LIBRARY`，避免命令行记参数 |

### 12.3 对 Escape 侧的直接结论

1. 原「自建 `KeygenBridge`」取消，M1 缩到 **0.5~1 天**。
2. 集成前先解决 **P0（异常）+ P1（路径编码）**，否则问题会在 Escape 里以「莫名退出」和「中文用户名下永远未激活」的形式出现。
3. P1/P2 的「指纹 / 机器文件 / license 信息」决定了产品形态：
   * 有机器文件导入导出 → 能支持**无网机房**（第 10 节问题 6）；
   * 有 license 信息 → UI 能显示到期与续费入口。
   建议在 M2 之前先定「要不要离线激活文件流程」，这决定了 C API 还要补几个函数。

### 12.4 v1.0.1 复核（2026-11-15 15:50，commit `24027e4`）

已修（对照 12.2）：

| 原问题 | 修法 | 结论 |
|---|---|---|
| P0 异常穿越 C 边界 | 新增 `callGuarded()` 模板，5 个操作 + `HasLocalLicense` 全部包 `try/catch`，映射到 `KEYGENSDK_ERROR_UNKNOWN` | ✅ 已解决 |
| P1 `local_license_path` 按 ACP 解释 | 新增 `toUtf8Path()`：`MultiByteToWideChar(CP_UTF8, …)` → `std::filesystem::path(std::wstring)`；头文件与 README 都注明「所有 `const char*` 字段是 UTF-8」 | ✅ 已解决（Escape 侧可以直接传 UTF-8 了） |
| P1 CRT 不可配 | CMake 新增缓存变量 `KEYGENSDK_MSVC_RUNTIME_LIBRARY`，默认 `MultiThreaded…DLL`（`/MD`），可传 `MultiThreaded$<$<CONFIG:Debug>:Debug>`（`/MT`） | ⚠️ 只作用于 `KeygenSDK` 目标，见下 |

仍待处理：

| 级别 | 问题 |
|---|---|
| **P1** | `MSVC_RUNTIME_LIBRARY` 只设在 `KeygenSDK` 上；`KeygenSDKTests` / `KeygenSDKBasicExample` / `KeygenSDKCApiExample` 仍是 `/MD` → 按 README 那条 `/MT` 命令构建（默认测试是开的）会 `LNK2038`。建议改为设置 `CMAKE_MSVC_RUNTIME_LIBRARY` 变量（`project()` 之后、`add_library` 之前）或逐目标设置 |
| **P2** | `toUtf8Path()` 转换失败时返回空 path → 静默回落到 SDK 默认路径 `%LOCALAPPDATA%\KeygenSDK\license.dat`，而 Escape 以为状态在 `%LOCALAPPDATA%\Escape\license.dat` → 授权状态分裂。建议让失败成为 `INVALID_CONFIGURATION` |
| **P3** | `exception.what()` 是 ACP 编码且可能含文件路径，与「`message` 是 UTF-8」的承诺不一致；建议固定英文串 + 错误码，或做 ACP→UTF-8 转换 |
| **P3** | `CApi.cpp` 直接 `#include <windows.h>`，破坏非 Windows 构建（CMake 里仍有 `if(WIN32)` 分支）；建议 `#ifdef _WIN32` + 兜底路径，另加 `WIN32_LEAN_AND_MEAN` |
| **P3** | `fillResult` 仍用 `strncpy`，可能把多字节字符截断；`CHANGELOG.md` 缺 `1.0.1` 条目 |
| 建议 | 加 `tests/test_c_api.cpp`：空指针、中文路径、17 个错误码↔字符串映射。这次修的两个问题都在「边界 + 编码」，正好用测试钉住 |

> 结论：**没有阻塞 M1 的问题**。Escape 的构建用 `-DKEYGENSDK_BUILD_TESTS=OFF -DKEYGENSDK_BUILD_EXAMPLE=OFF`
> 可以绕开 P1；P2/P3 可并行修。产品级缺口（机器指纹 / 机器文件导入导出 / license 元信息）本版未加，
> 仍取决于「要不要离线激活文件流程」。

### 12.5 v1.0.2 复核（2026-11-15 21:20，commit `e49db56`）

提交说明：「1.新增了运行库全局继承逻辑；2.修复可能的路径转化静默错位。」

| 12.4 提的问题 | v1.0.2 的处理 | 结论 |
|---|---|---|
| P1 CRT 只作用于 `KeygenSDK` 目标 | 把设置从「target 属性」搬到 `CMAKE_MSVC_RUNTIME_LIBRARY` **变量**，且放在任何 `add_*` 之前 → 库/测试/示例全部一致 | ✅ 修好 |
| P2 路径转换失败静默回落默认路径 | `utf8ToPath()` 改为返回 `bool`，`buildConfig()` 传播失败，`Create()` 返回 `NULL`；头注释写明「`local_license_path` 不是合法 UTF-8 时返回 NULL」 | ✅ 修好 |
| P3 `strncpy` 可能切断 UTF-8 | 新增 `copyMessage()`：先按 `capacity-1` 截断，再回退连续字节（`&0xC0 == 0x80`）→ 保证不切断码点 | ✅ 比原建议更彻底 |
| P3 `what()` 是 ACP 编码 | 不再把 `exception.what()` 写进 `message`，统一 `"internal error"` | ✅ 修好（代价是丢诊断信息，可接受） |
| P3 `windows.h` 破坏非 Windows 构建 | 加 `#ifdef _WIN32` + `WIN32_LEAN_AND_MEAN`，非 Windows 走 `path(utf8)` | ✅ 修好 |

仍剩（都不阻塞）：

| 级别 | 问题 |
|---|---|
| P3 | `CHANGELOG.md` 仍停在 `1.0.0`，`1.0.1` / `1.0.2` 没有条目（但都已打 tag） |
| P3 | 仍无 C API 测试（`tests/test_c_api.cpp` 不存在）。建议至少覆盖：空指针、非法 UTF-8 路径（应返回 NULL）、中文路径、17 个错误码↔字符串 |
| P3 | `CMAKE_MSVC_RUNTIME_LIBRARY` 是无条件赋值的普通变量 → 若别人用 `add_subdirectory()` 引入 SDK，会被强制改成 `/MD` 或 `/MT`。建议 `if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)` |
| P3 | `Create()` 返回 `NULL` 同时表示「OOM」和「路径不合法」，调用方无法区分；可在文档里说明，或加一个 out 错误码参数 |
| — | 产品级缺口未动：`MachineFingerprint` / `Get/SetMachineFile` / `GetLicenseInfo` |

### 12.6 M1 构建清单（关键配对，别配错）

`/MT` 只是编译端，**依赖库也必须是静态 CRT**，两边必须成对出现，否则照样 `LNK2038`：

| 编译端 | 依赖端 | 结果 |
|---|---|---|
| `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded…`（`/MT`） | vcpkg `x86-windows-static` | ✅ 正确配对 |
| `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded…`（`/MT`） | vcpkg `x86-windows`（动态，`/MD`） | ❌ `LNK2038` |
| 默认（`/MD`） | `x86-windows` | ✅ 但 Escape 的 x86 工程是 `/MT`，不能用 |

```powershell
vcpkg install curl[schannel]:x86-windows-static openssl:x86-windows-static nlohmann-json:x86-windows-static

cmake -S . -B build-x86-mt -G "Visual Studio 18 2026" -A Win32 -T v142 `
      -DVCPKG_TARGET_TRIPLET=x86-windows-static `
      -DCMAKE_MSVC_RUNTIME_LIBRARY='MultiThreaded$<$<CONFIG:Debug>:Debug>' `
      -DKEYGENSDK_BUILD_C_API=ON `
      -DKEYGENSDK_BUILD_TESTS=OFF -DKEYGENSDK_BUILD_EXAMPLE=OFF
cmake --build build-x86-mt --config Release
```

### 12.7 v1.0.3 复核（2026-11-15 22:15，commit `0b1ddc5`）

提交说明：「1.`Create` 增加可选 `out_error`；2.`CMAKE_MSVC_RUNTIME_LIBRARY` 仅在未定义时赋值；3.新增 `tests/test_c_api.cpp`」。

| 12.5/12.6 提的问题 | v1.0.3 的处理 | 结论 |
|---|---|---|
| `Create` 的 NULL 混了 OOM 与配置错误 | 增加 `KeygenSDK_ErrorCode* out_error` 出参，NULL 配置/非法 UTF-8 → `INVALID_CONFIGURATION`，分配失败 → `UNKNOWN` | ✅ 修好 |
| `CMAKE_MSVC_RUNTIME_LIBRARY` 无条件覆盖 | 改为 `if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)`；命令行 `-DKEYGENSDK_MSVC_RUNTIME_LIBRARY=…` 仍生效（CACHE 尊重已有值） | ✅ 修好 |
| 没有 C API 测试 | 新增 `tests/test_c_api.cpp`（121 行），覆盖空 `config`、非法 UTF-8 路径、中文路径、17 个错误码映射、空 client 各操作 | ⚠️ 见下，**编译不过** |
| CHANGELOG 缺 1.0.1/1.0.2 | 已补 1.0.1/1.0.2/1.0.3 | ✅ 已补，但条目内容错位（见下） |

**新问题（P1，CI 会红）**：`tests/test_client.cpp` 的 `main()` 里调用了 5 个 `testCApi*` 函数（L2387–2391），
但该文件的 `namespace KeygenSDKTests { … }` 声明块**没有这 5 个函数的声明**——它们是 `tests/test_c_api.cpp`
里另一个编译单元的定义，C++ 不声明就不能调用 → `C3861: 找不到标识符`。
默认 `KEYGENSDK_BUILD_C_API=OFF` 时 `test_c_api.cpp` 不参与编译、`#ifdef` 也不成立，所以默认构建看不出来；
一旦开 `-DKEYGENSDK_BUILD_C_API=ON` 且测试打开（默认就是开），测试目标就编不过。

修法（2 行级）：在 `test_client.cpp` 的声明块里补

```cpp
#ifdef KEYGENSDK_TEST_C_API
    void testCApiCreateNullConfig();
    void testCApiCreateInvalidUtf8Path();
    void testCApiCreateChinesePath();
    void testCApiErrorCodeToString();
    void testCApiNullClientOperations();
#endif
```

……并加一个 `KEYGENSDK_BUILD_C_API=ON` 的 CI 配置，否则这条路径永远没人跑。

其它（都不阻塞）：

| 级别 | 问题 |
|---|---|
| P2 | `Create` 成功时没有把 `*out_error` 置 `KEYGENSDK_ERROR_NONE`，复用变量的调用方可能读到上一次的旧错误 |
| P2 | 1.0.2 → 1.0.3 改了 `KeygenSDK_Client_Create` 签名（C 没有默认参数，属于 breaking change），按 semver 应发 1.1.0 或给兼容宏 |
| P3 | `testCApiCreateChinesePath` 只断言 `client != nullptr`，**没有验证路径真的转换正确**（转换错了也可能是非 NULL）。建议暴露 `GetLocalLicensePath()` 做往返断言，或用真实中文目录做落盘断言 |
| P3 | CHANGELOG 的 1.0.1 条目写了「C API 桥 + C API 测试」、1.0.2 条目写了「`out_error`」，实际都落在 1.0.3；与 tag 对应的 diff 不符 |
| P3 | 测试用 `assert`，Release（`NDEBUG`）下会全部失效（项目一贯风格，但 `ctest -C Release` 会「静默通过」） |

> 对 M1 的影响：**没有**（我们的构建是 `-DKEYGENSDK_BUILD_TESTS=OFF`）。但建议先把上面那 5 行声明补上，
> 否则 SDK 自己的 C API 测试等于没跑过。

### 12.8 v1.0.4 复核（2026-11-29，HEAD `c1ea870`）

v1.0.4 有三个提交：`57cf5ef`（功能）、`f6bbd52`（排查 CI 卡住）、`c1ea870`（修 UTF-8 严格校验）。

**产品级缺口全补上了**，正好对应 12.2/12.4 里我列的三项：

| 缺口 | v1.0.4 补的东西 |
|---|---|
| 拿不到机器指纹 | `KeygenSDK_MachineFingerprint(char* out, size_t size)`（C）/ `MachineIdentity::fingerprint` 暴露 |
| 不能导入/导出机器文件 | `KeygenSDK_Client_ExportMachineFile`（两段式：先传 `NULL` 查长度）/ `ImportMachineFile` |
| 没有 license 元信息 | `KeygenSDK_LicenseInfo { license_id[128]; expiry[64] }` + `KeygenSDK_Client_GetLicenseInfo`；C++ 侧 `licenseId()` / `licenseExpiry()` |

其它变化：

* `tests/test_client.cpp` 补了 9 个 `testCApi*` 声明（**我 12.7 报的编译错误已修**），并新增 `testImportMachineFile`、导出/导入/指纹/信息测试。
* `KEYGENSDK_BUILD_C_API` 默认改为 **ON**；C 示例挪到 `KEYGENSDK_BUILD_C_API_EXAMPLE`（默认 OFF）→ 默认构建不再需要 C 编译器。
* `utf8ToPath()` 改用 `MB_ERR_INVALID_CHARS`，非法 UTF-8 现在真的会让 `Create` 失败（此前 `flags=0` 会把非法字节替换成 U+FFFD，转换「成功」）。同时改成 `wide(size)` + `resize(size-1)` 并校验第二次调用返回值——正好是我 12.4 建议的写法。
* `copyMessage` 泛化成 `copyString(dst, dstSize, src)`，机器指纹/许可证信息复用同一套截断逻辑。

**仍需注意的三个语义坑（不是 bug，但会影响 Escape 的实现）：**

| 坑 | 说明 | 对策 |
|---|---|---|
| `licenseExpiry()` 只有 `verifyOffline()` 成功后才非空 | 激活（`activate`）或导入机器文件后它是空串，测试里也这么断言（激活后 `licenseExpiry().empty()`） | 激活成功后**再调一次** `verifyOffline()` 再刷新 UI；或 UI 上不显示「有效期」直到首次离线校验通过 |
| `ExportMachineFile` 返回 `0` 同时表示「出错」和「还没检出机器文件」 | 没有错误码通道 | 调用方把 `0` 当「无文件」处理即可，别当错误弹窗 |
| `ImportMachineFile` **要求已有本地许可证状态** | 它只是把机器文件写回本地 DPAPI 状态，`verifyOffline` 还会校验机器指纹一致 → 只能用于**同一台机器**的备份/恢复 | 见下：机房离线激活还需要一个能「自举」的入口 |

**结论：跨机器离线激活仍然做不了。** 机器文件里的指纹是「在线激活那台机器」的 MachineGuid 派生值，
`importMachineFile` 又要求本地已有 `licenseKey/licenseId/machineId/fingerprint`，所以在一台从未联网的机器上，
拿到「别人帮我签发好的机器文件」也导不进去。

如果「机房无网激活」是刚需，SDK 还需要一个自举 API，形如：

```cpp
Result activateOffline(const std::string& licenseKey, const std::string& machineFile);
```

流程会是：用户在离线机器上点「离线激活」→ 界面显示本机指纹（`KeygenSDK_MachineFingerprint`）→ 把指纹发给你 →
你在后台用 Keygen API 以该指纹建机器并 checkout 机器文件 → 用户把文件贴回客户端 →
`activateOffline(licenseKey, machineFile)` 写入本地状态并 `verifyOffline()` 通过。
（这需要 SDK 能从机器文件 payload 里取出 `licenseId` / `machineId`，目前 `importMachineFile` 不解析这些。）

### 12.9 更新后的 M1 构建命令（v1.0.4）

C API 默认已 ON，命令可以简化；`-DKEYGENSDK_BUILD_C_API_EXAMPLE=OFF` 是默认值，写出来只是为了明确：

```powershell
cmake -S . -B build-x86-mt -G "Visual Studio 18 2026" -A Win32 -T v142 `
      -DVCPKG_TARGET_TRIPLET=x86-windows-static `
      -DCMAKE_MSVC_RUNTIME_LIBRARY='MultiThreaded$<$<CONFIG:Debug>:Debug>' `
      -DKEYGENSDK_BUILD_C_API_EXAMPLE=OFF `
      -DKEYGENSDK_BUILD_TESTS=OFF -DKEYGENSDK_BUILD_EXAMPLE=OFF
cmake --build build-x86-mt --config Release
```

### 12.10 M1 已验证（2026-11-29）

在本机用 v1.0.4（HEAD `c1ea870`）+ VS18 的 **v142 工具集（x86）** + **`/MT`** 完成了 M1 冒烟：

* 构建：`KeygenSDK.lib`（Release/x86/`/MT`）+ `KeygenSDKSmoke.exe` 全部编译通过；
* 依赖来自现有的 `build-vs-x86\vcpkg_installed\x86-windows`（**动态** triplet），`libcurl.dll / libcrypto-3.dll / z.dll` 由 vcpkg 工具链自动拷贝到 exe 目录；
* 冒烟全绿（21 项断言，`SMOKE OK`）：NULL 配置、非法 UTF-8 路径 → `INVALID_CONFIGURATION`；中文路径 → 创建成功；机器指纹非空；`loadLocalLicense` 无状态；`verifyOffline` → `OFFLINE_DATA_MISSING`；`exportMachineFile` → 0；license 信息为空；`validateOnline("")` → `INVALID_LICENSE`；错误码映射。

**结论**：x86 + `/MT` + C API「能不能链起来、能不能跑」这条唯一不确定的链路，已经确认 OK。

**尚未验证**：`x86-windows-static` 的单 exe 静态打包。它需要 vcpkg 重新下载 openssl/curl 源码并做静态编译，
本次沙箱里 `curl.exe` 的 schannel 拿不到 TLS 凭据（`SEC_E_NO_CREDENTIALS`）下不了源码，所以用了现成的动态依赖来跑冒烟。
这一步是纯打包问题（不是代码风险），后续在有网环境或由你本机执行
`vcpkg install curl[schannel]:x86-windows-static openssl:x86-windows-static nlohmann-json:x86-windows-static` 即可。

产物与脚本（可复用/复查）：

* 构建脚本：[`build/m1-build.ps1`](../../build/m1-build.ps1)
* 冒烟源码：`build/KeygenSDKSmoke/smoke.cpp`（含 CMakeLists）
* SDK 源码副本：`third_party/KeygenSDK-src`（v1.0.4）
* 产物：`build/keygensdk-m1/Release/KeygenSDKSmoke.exe` + 3 个 DLL + `keygen-sdk-build/Release/KeygenSDK.lib`

### 12.11 真实 key 联调发现：strict 许可需要 fingerprint scope（2026-11-30）

用你给的订阅 key + `https://license.staredium.online` 做了真实联调，**发现 SDK 有个必须修的坑**：

**你的许可**（从 validate-key 响应里读到的）：

* 订阅：policy `duration = 2629746s` ≈ 30.4 天（月付），license 当前 `expiry = 2026-12-30`，`status = ACTIVE`
* `strict = true`（要求机器绑定）、`maxMachines = 1`、`requireHeartbeat/requireCheckIn = false`

**根因**：`strict` 许可的 `validate-key` 必须带 `meta.scope.fingerprint`；SDK 原版不发 scope：

| validate-key 请求 | 服务器返回 |
|---|---|
| 不带 scope（SDK 原版） | `FINGERPRINT_SCOPE_REQUIRED`（SDK 映射成 `invalid_license`） |
| 带 scope（本机指纹，未激活） | `NO_MACHINE`（SDK 也映射成 `invalid_license`，`activate()` 第一步就失败） |

**修复（`src/Client.cpp` 四处，已在工作区副本验证）**：

1. `validateLicense()` 增加 `fingerprint` 参数，请求体加 `meta.scope.fingerprint`；
2. `NO_MACHINE` 视为「许可有效、需激活」的成功态（不是错误）；
3. `mapValidationCode()` 补 `FINGERPRINT_SCOPE_REQUIRED` / `FINGERPRINT_SCOPE_MISMATCH` 映射；
4. `validateOnline` / `activate` 先算指纹并传入。

**验证结果**（`KeygenSDKActcheck.exe` 跑真实服务器）：

```
activate:   ok=1 err=none  msg=Machine activation succeeded.
hasLocalLicense=1
licenseId=5260220b-37db-4854-b546-7fce28ce0f43
exportMachineFile required=3722
deactivate: ok=1 err=none  msg=Machine deactivation succeeded.
```

→ 机器创建 + 机器文件 checkout + DPAPI 落盘 + 停用清理，全链路 OK（测试后已 deactivate，机器槽位已释放）。

**还差一个关键输入：`accountPublicKey`（Ed25519 公钥 hex）**。`verifyOffline()` 离线校验机器文件必须用它；
没有它，离线「校验订阅是否到期」跑不起来。请在 Keygen 后台 Account 设置里找到该 hex 发我。

**订阅离线校验的边界（设计上要知道）**：离线时 SDK 只能校验**机器文件 TTL**（`meta.expiry`），
看不到 license 的实时到期（2026-12-30）。也就是说用户断网后最多用到机器文件 TTL 到期为止。
若要求「订阅一到期就立刻停用」，需要把机器文件 TTL 设短 + 定期联网 re-check（Keygen 的 `requireCheckIn`/心跳），
或在 Escape 里自己做「每 N 天强制联网复核」。这个要在 M2 定下来。

### 12.12 v1.0.5(1.1.0) + 离线链路验证通过（2026-12-01）

SDK v1.0.5 已合入全部 P0/P1/P2 修复（fingerprint scope、licenseExpiry 拆分、out_error 重置、1.1.0+兼容宏、
ExportMachineFile 出参、GetLocalLicensePath、/UNDEBUG+TIMEOUT、/utf-8、what() 转 UTF-8）。本地仓库 HEAD = `e9064bb`。

用真实 key + `accountPublicKey=6fd9350f…3804` 重跑完整链路（`KeygenSDKActcheck2.exe`），**全通**：

```
[1] activate:   ok   licenseId=5260220b-…   expiry(license)=2026-12-30T05:30:39.174Z
[2] 重开进程 loadLocalLicense: ok  hasLocal=1
[3] verifyOffline(公钥): ok   machine_file_expiry=2027-01-01T06:01:39.849Z
[4] deactivate: ok
```

结论：

* 严格许可的在线激活 ✅、DPAPI 落盘/恢复 ✅、**离线 Ed25519+AES-GCM 校验 ✅**、停用清理 ✅。
* `licenseExpiry()` 是「许可证真实到期」（在线才有值，重启后为空）；`machineFileExpiry()` 是「机器文件 TTL」（离线校验后才有值）。
* 本许可的离线窗口 ≈ 1 个月（TTL 到 2027-01-01），与月付周期对齐——订阅到期后，用户断网最多还能用这一个 TTL 周期，符合预期。

→ SDK 侧已彻底就绪，可以正式进入 M2（Escape 集成）。
