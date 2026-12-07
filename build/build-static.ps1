# ============================================================================
#  Escape 单体静态 exe 构建脚本
#
#  产物：Release\Escape.exe（无 libcrypto-3.dll 依赖，仅系统 DLL）
#
#  步骤：
#    1) 静态 OpenSSL（3.6.4，VC-WIN32 no-shared，v142 工具集）
#    2) 静态 KeygenSDK.lib（链接上面的静态 OpenSSL）
#    3) Escape.exe（Release|Win32，v142，链接静态库）
#    4) dumpbin 验证无 libcrypto-3.dll 依赖
#
#  用法：
#    powershell -NoProfile -ExecutionPolicy Bypass -File build\build-static.ps1
#    powershell ... -File build\build-static.ps1 -ForceOpenSSL    # 强制重编 OpenSSL
#    powershell ... -File build\build-static.ps1 -ForceSDK        # 强制重编 SDK
# ============================================================================
param(
    [switch]$ForceOpenSSL,
    [switch]$ForceSDK
)
$ErrorActionPreference = 'Stop'

$root       = 'D:\Project\Escape'
$opensslVer = '3.6.4'
$opensslSrc = Join-Path $root "build\openssl-$opensslVer"
$opensslTgz = Join-Path $root "build\openssl-src\openssl-$opensslVer.tar.gz"
$opensslDst = Join-Path $root 'build\openssl-static'
$sdkBuild   = Join-Path $root 'build\keygensdk-static'
$sdkLib     = Join-Path $sdkBuild 'Release\KeygenSDK.lib'
$cryptoLib  = Join-Path $opensslDst 'lib\libcrypto.lib'
$nlohmann   = 'C:\Users\19697\Documents\KeygenSDK\KeygenSDK\build-vs-x86\vcpkg_installed\x86-windows\share\nlohmann_json'

$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$msb   = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'

function Step($m) { Write-Host "`n==> $m" -ForegroundColor Cyan }
function Fail($m) { throw $m }

# ---- 1) OpenSSL 静态库 ----
if ($ForceOpenSSL -or -not (Test-Path $cryptoLib)) {
    Step "构建静态 OpenSSL $opensslVer（v142 工具集）"
    if (-not (Test-Path $opensslSrc)) {
        Step "下载并解压 OpenSSL 源码"
        New-Item -ItemType Directory -Force -Path (Split-Path $opensslTgz) | Out-Null
        $dlFile = Join-Path $env:TEMP 'dl-openssl.py'
        $code = @"
import urllib.request
url = 'https://www.openssl.org/source/openssl-$opensslVer.tar.gz'
print('downloading', url)
urllib.request.urlretrieve(url, r'$opensslTgz')
print('ok')
"@
        Set-Content -Path $dlFile -Value $code -Encoding UTF8
        python $dlFile
        tar.exe -xzf $opensslTgz -C (Join-Path $root 'build')
    }
    cmd /c (Join-Path $root 'build\build-openssl-static-v142.bat')
    if (-not (Test-Path $cryptoLib)) { Fail "OpenSSL 静态构建失败：缺少 $cryptoLib" }
}

# ---- 2) 静态 KeygenSDK.lib ----
if ($ForceSDK -or -not (Test-Path $sdkLib)) {
    Step "构建静态 KeygenSDK.lib"
    & $cmake -S (Join-Path $root 'third_party\KeygenSDK-src') -B $sdkBuild `
        -G 'Visual Studio 18 2026' -A Win32 -T v142 `
        -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DKEYGENSDK_MSVC_RUNTIME_LIBRARY=MultiThreaded `
        -DOPENSSL_ROOT_DIR="$opensslDst" -Dnlohmann_json_DIR="$nlohmann" `
        -DKEYGENSDK_BUILD_TESTS=OFF -DKEYGENSDK_BUILD_EXAMPLE=OFF -DKEYGENSDK_BUILD_C_API_EXAMPLE=OFF `
        -DKEYGENSDK_BUILD_UPDATE_EXAMPLE=OFF -DKEYGENSDK_BUILD_C_API_UPDATE_EXAMPLE=OFF
    if ($LASTEXITCODE -ne 0) { Fail 'KeygenSDK 配置失败' }
    & $cmake --build $sdkBuild --config Release
    if (-not (Test-Path $sdkLib)) { Fail "KeygenSDK 构建失败：缺少 $sdkLib" }
}

# ---- 3) Escape.exe（静态链接） ----
Step "构建 Escape.exe（静态链接）"
& $msb (Join-Path $root 'Escape\Escape.vcxproj') /p:Configuration=Release /p:Platform=Win32 /p:SolutionDir="$root\" /m /v:m /nologo
$exe = Join-Path $root 'Release\Escape.exe'
if (-not (Test-Path $exe)) { Fail 'Escape 构建失败' }

# ---- 4) 验证依赖 ----
Step "验证 Escape.exe 依赖（应无 libcrypto-3.dll）"
$dumpbin = Get-ChildItem 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC' -Recurse -Filter dumpbin.exe -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match 'Hostx64\\x64' } | Select-Object -First 1 -ExpandProperty FullName
$deps = & $dumpbin /dependents $exe 2>&1 | Out-String
if ($deps -match 'libcrypto-3\.dll') { Fail 'Escape.exe 仍依赖 libcrypto-3.dll' }

Write-Host "`nOK  静态单体 exe 已生成：" -ForegroundColor Green
Get-Item $exe | Select-Object FullName, Length, LastWriteTime | Format-List
