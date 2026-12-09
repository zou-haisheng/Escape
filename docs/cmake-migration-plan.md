# Escape 项目：MSBuild(v142) → CMake 架构迁移规划

> 目标：把 Escape 从 v142 的 `.sln/.vcxproj` 迁移到 **CMake**，统一构建系统，
> 契合 Visual Studio 2026 对 CMake 项目**强制 vcpkg 清单模式 + baseline** 的要求，
> 并顺势消解待办清单里的历史包袱。

---

## 1. 动机

| 痛点 | 说明 |
|---|---|
| v142 太老 | 与 VS 2026 默认工具集（v145 / MSVC 14.52）脱节；静态 OpenSSL 已暴露 `__dtoul3_legacy` 这类 ABI 断裂问题。 |
| 构建体系割裂 | 5 个 `.vcxproj` + 手工接 KeygenSDK/OpenSSL 路径，难维护、难 CI。 |
| KeygenSDK 已是 CMake | 上游 v1.1.0 是标准 CMake 库，直接 `add_subdirectory`/`find_package` 即可，无需再手工拷 `.lib`。 |
| vcpkg 规范化 | 用清单模式 + baseline，把 OpenSSL/nlohmann-json 交给 vcpkg，替代之前手工编 OpenSSL 源码的做法。 |

---

## 2. 现状盘点

### 2.1 工程清单（`Escape.sln`）

| 工程 | 类型 | 当前工具集 | 关键依赖 | 迁移策略 |
|---|---|---|---|---|
| **Escape** | Win32 exe | v142 | EscapeUI.lib、EscapeUpdater.lib、KeygenSDK.lib、libcrypto(静态)、winhttp/crypt32/bcrypt/advapi32、PCH `stdafx.h`、内嵌资源 | 主目标，迁移 |
| **EscapeUI** | 静态库 | v142 | sciter（vendored `sciter-sdk`，动态 LoadLibrary + 资源内嵌）、HTML/PNG 资源 | 迁移为静态库 |
| **EscapeHooks** | Win32 DLL | v142 | mhook、disasm-lib（vendored） | 迁移为 DLL |
| **EscapeDriver** | 内核驱动 | v142（实际需 WDK 工具集） | WDK（`ntifs.h` 等） | **暂不迁移**（见 §7.1） |
| **EscapeUpdater** | 静态库 | v142 | 老 curl 7.43 | **废弃删除**（已被 KeygenSDK Distribute 更新替代） |

### 2.2 依赖归类

| 依赖 | 来源 | CMake 下的处理 |
|---|---|---|
| KeygenSDK | `third_party/KeygenSDK-src`（上游 CMake） | `add_subdirectory` 或 `FetchContent` 固定 tag；链接 `KeygenSDK::KeygenSDK` |
| OpenSSL(Crypto) | 之前手工源码编译的静态 `libcrypto.lib` | 改为 **vcpkg `openssl`**（triplet `x86-windows-static`，静态） |
| nlohmann-json | 头文件 | vcpkg `nlohmann-json` |
| sciter | vendored `EscapeUI/sciter-sdk`（老版） | 保持 vendored，头文件 include + 运行时 `LoadLibrary`（DLL 内嵌为资源） |
| mhook / disasm-lib | vendored `EscapeHooks/` | 直接编进 EscapeHooks 源码 |
| curl | `EscapeUpdater/curl`（7.43） | **删除** |

### 2.3 编码与资源

- 编码混杂：`App.cpp/App.h`=GBK、`Escape.rc`=UTF-16LE、部分 UTF-8 BOM。
- 资源内嵌：`Escape.rc` + `EscapeUI.rc` 内嵌 HTML/PNG/ico/`EscapeHooks.dll`/`EscapeDriver.sys`/`sciter.dll`。
- **迁移是统一编码的机会**：全部转 **UTF-8** + 全局 `/utf-8`，彻底告别 C4819/乱码。

---

## 3. 目标架构

```
Escape/
├─ CMakeLists.txt                  # 顶层：project + add_subdirectory
├─ CMakePresets.json               # VS 2026 集成（configure/build/test preset）
├─ vcpkg.json                      # 清单：openssl、nlohmann-json
├─ vcpkg-configuration.json        # baseline（VS 强制）
├─ cmake/                          # 公共 helper（资源、编码、triplet）
├─ Escape/
│   ├─ CMakeLists.txt              # 可执行文件 + 资源 + 链接
│   └─ License/{LicenseService,EscapeUpdate}.cpp/.h
├─ EscapeUI/
│   └─ CMakeLists.txt              # 静态库（sciter 头文件 + 资源）
├─ EscapeHooks/
│   └─ CMakeLists.txt              # DLL
├─ EscapeUpdater/                  # 删除（或保留但不再构建）
├─ EscapeDriver/                   # 保留 .vcxproj（暂不迁移，见 §7.1）
└─ third_party/KeygenSDK-src/      # 或改为 FetchContent
```

---

## 4. vcpkg（VS 2026 内置）+ 清单 + baseline

### 4.1 内置 vcpkg

- 路径：`C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg\`
- 版本：`2026-09-26-51bf87ca...`（VS 2026 自带）
- VS 2026 打开含 `vcpkg.json` 的 CMake 工程会自动调用它；**不需要**再用 `D:\vcpkg`（旧的那个）。

### 4.2 清单与 baseline（VS 2026 强制）

`vcpkg.json`：

```json
{
  "name": "escape",
  "version-string": "1.0.1",
  "dependencies": [
    "openssl",
    "nlohmann-json"
  ]
}
```

`vcpkg-configuration.json`（baseline，VS 强制要求）：

```json
{
  "default-registry": {
    "kind": "builtin",
    "baseline": "<vcpkg git commit hash>"
  }
}
```

- baseline 用 VS 的「项目 → 添加 vcpkg 清单」自动生成，或取内置 vcpkg 的 `vcpkg-version.txt` / `vcpkg x-set-baseline`。
- 注意：OpenSSL 是版本敏感依赖，baseline 一旦定下就锁死，避免漂移。

### 4.3 triplet

- Release/Debug 都用 **`x86-windows-static`**（静态 CRT `/MT`，静态 OpenSSL，正好替代之前手工编的静态库）。
- 在 `CMakePresets.json` 里配 `VCPKG_TARGET_TRIPLET=x86-windows-static` + `VCPKG_INSTALLED_DIR`（默认即可）。
- 静态 CRT 由 `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`（Debug 用 `MultiThreadedDebug`）控制，与 triplet 一致。

---

## 5. 各工程迁移方案

### 5.1 顶层 `CMakeLists.txt`

- `project(Escape VERSION 1.0.1 LANGUAGES CXX RC)`；
- 全局 `add_compile_options(/utf-8)`；
- 统一 `CMAKE_MSVC_RUNTIME_LIBRARY`；
- `add_subdirectory(third_party/KeygenSDK-src)`（或 `FetchContent` 固定 tag）；
- 顺序：KeygenSDK → EscapeUI → EscapeHooks → Escape。

### 5.2 EscapeUI（静态库）

- `add_library(EscapeUI STATIC ...)`；
- include：`sciter-sdk/include`；
- sciter 不链接（运行时 `LoadLibrary`），只编 HTML/UI 代码；
- 资源（`.rc` + HTML/PNG）作为 source 加入，用 `target_sources` + `CMAKE_RC_FLAGS`；
- `target_precompile_headers(EscapeUI PRIVATE stdafx.h)`。

### 5.3 EscapeHooks（DLL）

- `add_library(EscapeHooks SHARED ...)`；
- 源：`EscapeHooks.cpp` + `disasm-lib/*` + `mhook-lib/*`；
- 链接 `Version.lib shlwapi.lib user32 gdi32 advapi32 shell32`（系统库）；
- 定义 `ESCAPEHOOKS_EXPORTS`（原 `JIYUKILLERVIRUS_EXPORTS`）。

### 5.4 Escape（可执行文件）

- `add_executable(Escape WIN32 ...)`；
- 链接：`EscapeUI` + `EscapeHooks`(仅内嵌其 DLL 资源，不链接) + `KeygenSDK::KeygenSDK` + `OpenSSL::Crypto` + `winhttp crypt32 bcrypt advapi32 ws2_32`；
- **不再链接 `EscapeUpdater`**；
- 资源：`Escape.rc`（含 `EscapeUI.rc`、内嵌 `EscapeHooks.dll`、`EscapeDriver.sys`、`sciter.dll`、图标）；
- `target_precompile_headers(Escape PRIVATE stdafx.h)`；
- 产物：`Escape.exe`（静态，无 `libcrypto-3.dll`）。

### 5.5 KeygenSDK

- 优先 `FetchContent`（pin 到上游 tag，如 `v1.1.0`）或保留 vendored `add_subdirectory`；
- 它内部 `find_package(OpenSSL)`/`find_package(nlohmann_json)` 走 vcpkg，自动拿到静态库。

### 5.6 EscapeUpdater（删除）

- 全项目只剩 `BugReportWindow.cpp` 的 `JUpdater_CheckInternet()` 一处引用；
- 用 WinINet/`InternetGetConnectedState` 或直接去掉这个检查替代，然后**删除 `EscapeUpdater` 工程与 `curl/` 目录**。

---

## 6. 关键技术点与风险

| 点 | 处理 |
|---|---|
| PCH（stdafx.h） | `target_precompile_headers` |
| 编码混杂 | 迁移时全部转 UTF-8 + 全局 `/utf-8`（一次性解决 C4819/乱码） |
| `.rc` 资源内嵌 DLL/HTML | `target_sources` 加 `.rc`，资源路径相对 CMake 源码目录 |
| sciter 老版（2021） | 保持 vendored，不动 |
| `/MT` 静态 CRT | `CMAKE_MSVC_RUNTIME_LIBRARY` + `x86-windows-static` |
| GBK 字符串常量（宽字符中文） | 转 UTF-8 后配合 `/utf-8`，宽字面量 `L"…"` 不受影响 |
| 驱动（WDK） | 见 §7.1，暂不迁移 |

---

## 7. 待办事项融合

### 7.1 驱动（EscapeDriver）+ WDK

- 内核驱动 CMake 支持仍不成熟（WDK 主要面向 MSBuild 的 `WindowsKernelModeDriver10.0` 工具集）。
- **建议**：迁移初期**保留 `EscapeDriver.vcxproj` 不迁**，或直接把 `EscapeDriver.sys` 作为**预编译产物**提交，CMake 只负责内嵌它。
- 若坚持 CMake 化：用 WDK 的 CMake 工具链（Windows 11 WDK 的 `WindowsKernelModeDriver` + `msvc-wdk`），风险较高、收益低，排在最后。

### 7.2 Debug `/MTd`

- CMake + triplet `x86-windows-static`（Debug）→ 自动拿到 debug 版静态 OpenSSL + `/MTd`，**顺带解决「缺 Debug 库」的旧待办**。

### 7.3 静态单 exe

- 由 vcpkg `openssl`（x86-windows-static 静态）+ `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` 直接达成；
- 替代之前手工编 OpenSSL 源码的 `build/openssl-static`（可清理）。

### 7.4 边界回归

- 迁移后按清单回归：激活 → 重启离线进 → 设置页授权/解绑 → Pro 门禁 → 检查更新 → 静默更新链路。

### 7.5 托盘菜单 sciter 竞态崩溃

- 不阻塞迁移，但迁移后 Sciter 仍在同进程，需继续排查（`MainWindow` 关闭驻留托盘时的 use-after-free）。

---

## 8. 分阶段实施步骤

| 阶段 | 内容 | 交付 |
|---|---|---|
| P1 | 顶层 `CMakeLists.txt` + `vcpkg.json` + `vcpkg-configuration.json` + `CMakePresets.json`；接入 KeygenSDK + vcpkg openssl | 能 configure + 编译 KeygenSDK |
| P2 | 迁移 EscapeUI（静态库）+ EscapeHooks（DLL） | 两个库在 CMake 下编译通过 |
| P3 | 迁移 Escape（exe）：资源内嵌、链接全部、PCH、/utf-8 | `Escape.exe` 编译通过 |
| P4 | 删除 EscapeUpdater + 替换 `JUpdater_CheckInternet` | 无 curl 依赖 |
| P5 | 处理 EscapeDriver（保留 vcxproj 或预编译 sys） | 驱动不再阻塞整体构建 |
| P6 | 全量回归 + 清理旧 `.sln/.vcxproj`、`build/openssl-static`、`build/keygensdk-*` | 单一 CMake 构建体系 |

---

## 9. 验证标准

1. VS 2026 打开工程即识别 vcpkg 清单 + baseline，无手工配置；
2. `CMakePresets.json` 一键 configure/build（Release + Debug）；
3. 产出：`Escape.exe`（`dumpbin /dependents` 无 `libcrypto-3.dll`）、`EscapeHooks.dll`、`EscapeDriver.sys`（预编译或单独构建）；
4. 功能回归通过（授权门禁/激活/解绑/Pro 门禁/更新/静默更新）；
5. 全源码 UTF-8 + `/utf-8`，无 C4819 警告。
