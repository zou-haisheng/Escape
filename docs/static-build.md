# Escape 单体静态 exe 构建步骤

> **一键构建（推荐）**：`powershell -NoProfile -ExecutionPolicy Bypass -File build\build-static.ps1`
> 会自动跳过已编好的 OpenSSL / SDK，只做增量；末尾用 dumpbin 校验无 `libcrypto-3.dll` 依赖。
> 下面保留手动步骤，供排查或首次从零开始参考。

> 目标：把 `libcrypto-3.dll` 静态链进 `Escape.exe`，得到**无外部 DLL 依赖**的单体 exe，
> 用于上传到 Keygen Distribute 作为更新 artifact。
>
> 当前 `Release\Escape.exe` 依赖 `libcrypto-3.dll`（动态）。静态化需要 **OpenSSL 静态库**，
> 这一步必须联网（vcpkg 下载 OpenSSL 源码编译），请在**你的本机**（有网）执行。

---

## 1. 安装静态 OpenSSL（x86）

```powershell
D:\vcpkg\vcpkg.exe install openssl --triplet x86-windows-static
```

装好后静态库在 `D:\vcpkg\installed\x86-windows-static\lib\libcrypto.lib`（约 5-10MB，是完整静态库，非 import lib）。

## 2. 用静态 triplet 重编 KeygenSDK

```powershell
cmake -S C:\Users\19697\Documents\KeygenSDK\KeygenSDK -B C:\Users\19697\Documents\KeygenSDK\KeygenSDK\build-vs-x86-static `
  -A Win32 -T v142 `
  -DCMAKE_TOOLCHAIN_FILE=D:/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_TARGET_TRIPLET=x86-windows-static `
  -DKEYGENSDK_MSVC_RUNTIME_LIBRARY=MultiThreaded `
  -DKEYGENSDK_BUILD_TESTS=OFF -DKEYGENSDK_BUILD_EXAMPLE=OFF -DKEYGENSDK_BUILD_C_API_EXAMPLE=OFF `
  -DKEYGENSDK_BUILD_UPDATE_EXAMPLE=OFF -DKEYGENSDK_BUILD_C_API_UPDATE_EXAMPLE=OFF

cmake --build C:\Users\19697\Documents\KeygenSDK\KeygenSDK\build-vs-x86-static --config Release
```

产物：`build-vs-x86-static\Release\KeygenSDK.lib`（静态 OpenSSL 版）。

## 3. 让 Escape 链接静态 libcrypto

改 `Escape\Escape.vcxproj` 的 `Release|Win32`：

1. `AdditionalLibraryDirectories` 里把静态库目录加进去：
   `D:\vcpkg\installed\x86-windows-static\lib;`
2. `AdditionalDependencies` 里：
   - `libcrypto.lib` 保持（但现在是静态版，来自上面的静态目录）；
   - 补上 OpenSSL 静态的传递依赖：`ws2_32.lib;user32.lib;`（`crypt32.lib;advapi32.lib` 你已有了）；
   - 可以删掉 `libcrypto-3.dll` 的运行时拷贝（不再需要）。
3. 用上一步的静态 `KeygenSDK.lib` 替换原来动态版链接。

重建后验证：`dumpbin /dependents Release\Escape.exe` 里应该**没有 `libcrypto-3.dll`**，只有系统 DLL（KERNEL32/USER32/…）。

## 4. 上传为 artifact

- 在 Keygen Distribute 给 product `975505b6-80d3-460b-b2a7-a27f7f07f121` 建 release；
- artifact：**平台 windows、架构 x86**，上传 `Escape.exe`；
- 用你的 Ed25519 私钥签名（公钥 `dabdf1d4…` 已写进 `EscapeUpdate.cpp`）；
- 客户端「检查更新」→ 下载 → 验签 → 以 `-install-full` 静默替换并重启。

---

## 备注

- 本沙箱内 vcpkg 下载被 TLS 阻断（`curl error 35 SSL connect error`），所以我无法在这里跑静态构建；
  上面的命令你本机有网可直接跑。
- 若静态链接后体积/启动有异常，先确认 `CMAKE_MSVC_RUNTIME_LIBRARY` 两边都是 `MultiThreaded`（`/MT`），避免 CRT 混用。
