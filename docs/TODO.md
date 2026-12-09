# Escape 待做清单（TODO）

> 按优先级排列。状态：✅ 完成 / 🔶 进行中 / ⬜ 待做。

## 崩溃与稳定性

- ⬜ **托盘右键菜单 → sciter 竞态崩溃**（暂缓，用户要求先记录不修）
  - 现象：关闭主窗口后，托盘右键弹出菜单 → 白菜单闪一下 → 菜单与图标一起消失 → 崩溃页。
  - 复现：间歇性（同操作第二次可能不崩）。
  - 结论：dump 解析显示异常从 **sciter.dll** 抛出（C++ 异常 0xE06D7363，throwInfo 位于 sciter.dll）。
    链路：`TrackPopupMenu(托盘菜单)` → 某菜单项触发 → 主窗口已销毁仍被 sciter 操作 → use-after-free 竞态。
  - 与授权/Pro 门禁无关（门禁只在命令分发层，托盘菜单不走那里）。
  - 待查点：`MainWindow` 关闭但驻留托盘时，各托盘菜单项 `WM_COMMAND` 对已销毁 sciter 窗口的访问。

## 更新机制（Keygen Distribute 改造）

- ✅ **用 KeygenSDK v1.1.0 的 `UpdateClient`（Keygen Distribute）替换旧的 EscapeUpdater**
  - 已完成：SDK 同步 v1.1.0 + `EscapeUpdate` 服务 + 主窗口检查更新 + 更新窗口下载（后台线程/进度/取消）+ Ed25519ph+SHA-512 校验 + 静默更新（卸载极域 → 提权 `-install-full` 替换重启）。
  - 配置：OPEN 分发 / productId `975505b6-80d3-460b-b2a7-a27f7f07f121` / arch x86 / 公钥 `dabdf1d4…`（编译进 `EscapeUpdate.cpp`）。

## 驱动（EscapeDriver 内核驱动，暂缓）

- ⬜ **方案 A：安装 WDK**
  - VS Installer → 修改 → 单个组件 → 勾选「Windows Driver Kit」→ 安装（或从微软官网下载 Windows 11 WDK）。
  - 验证：`C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\km\ntifs.h` 存在。
- ⬜ **方案 1：改驱动工程适配新 WDK**（`EscapeDriver.vcxproj`）
  - `<ConfigurationType>` → `Driver`
  - `<PlatformToolset>` → `WindowsKernelModeDriver10.0`
  - `<WindowsTargetPlatformVersion>` → `10.0.26100.0`
  - 删除硬编码的 `<IncludePath>`（老 WDK 8.1 / 10.0.17763）
  - 注意：静态 exe 不需要驱动，`Release\EscapeDriver.sys` 已存在，此项不阻塞发布。

## 授权改造收尾（可选，不阻塞功能）

- ⬜ **两张版本图片需更新**：`EscapeUI/res/version-text.png`（327×27 版本文字条）+ `VERSION-DETAIL.png`，里面可能画了旧版本号，需按新设计稿重做（用户提供原稿后处理）。
- ⬜ 边界回归：换机超限 / 时钟回拨 / 离线过期 / 便携模式 / 更新器链路。
- ⬜ Debug 配置：需要一份 `/MTd` 的 KeygenSDK.lib（目前只接好 Release `/MT`）。
- ✅ 单 exe 静态打包：已用 OpenSSL 3.6.4 源码（VC-WIN32 `no-shared`，v142 工具集）编出静态 `libcrypto.lib`（`build\openssl-static`）+ 静态 `KeygenSDK.lib`（`build\keygensdk-static`），`Release\Escape.exe` 已无 `libcrypto-3.dll` 依赖（dumpbin 验证，仅系统 DLL）。

## 记录

- 2026-12-06：新增「托盘菜单 sciter 竞态崩溃」到待做（暂不修，用户明确要求先记录）。
- 2026-12-06：开始更新机制改造（Keygen Distribute）。
