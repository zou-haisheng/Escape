# ============================================================================
# 项目依赖集中管理
#
#   - vcpkg 清单依赖（openssl / nlohmann-json）：由 vcpkg.json 声明，vcpkg 工具链自动解析
#   - KeygenSDK：FetchContent 从 GitHub 拉取
#   - sciter / disasm / mhook：vendored 第三方，作为独立 CMake 目标
#   - Win32 系统库：统一成 escape_win32 INTERFACE 目标
# ============================================================================

# ---- 1) KeygenSDK：vcpkg 清单依赖（keygensdk 端口，见 vcpkg-overlay-ports/keygensdk） ----
find_package(KeygenSDK CONFIG REQUIRED)

# ---- 2) sciter：头文件接口（运行时 LoadLibrary("sciter.dll")，无需链接 lib） ----
add_library(sciter INTERFACE)
target_include_directories(sciter INTERFACE ${CMAKE_SOURCE_DIR}/EscapeUI/sciter-sdk/include)

# ---- 3) disasm-lib：vendored C 反汇编库 ----
add_library(disasm STATIC
    ${CMAKE_SOURCE_DIR}/EscapeHooks/disasm-lib/cpu.c
    ${CMAKE_SOURCE_DIR}/EscapeHooks/disasm-lib/disasm.c
    ${CMAKE_SOURCE_DIR}/EscapeHooks/disasm-lib/disasm_x86.c
    ${CMAKE_SOURCE_DIR}/EscapeHooks/disasm-lib/misc.c
)
target_include_directories(disasm PUBLIC ${CMAKE_SOURCE_DIR}/EscapeHooks/disasm-lib)

# ---- 4) mhook：vendored API hook 库 ----
add_library(mhook STATIC
    ${CMAKE_SOURCE_DIR}/EscapeHooks/mhook-lib/mhook.cpp
)
target_include_directories(mhook PUBLIC ${CMAKE_SOURCE_DIR}/EscapeHooks/mhook-lib)

# ---- 5) Win32 系统库（统一 INTERFACE 目标） ----
add_library(escape_win32 INTERFACE)
target_link_libraries(escape_win32 INTERFACE
    winhttp crypt32 bcrypt ws2_32
    ntdll iphlpapi mpr comctl32 wininet wldap32 dbghelp shlwapi
    winspool comdlg32 ole32 oleaut32 uuid odbc32 odbccp32 version
)
