cmake_minimum_required(VERSION 3.25)

project(Escape VERSION 1.0.1 LANGUAGES C CXX RC)

# 编码：暂缓统一 UTF-8，先保持旧 MSBuild 的默认代码页（GBK 源文件 + UTF-8 BOM 新文件都能正确识别）。
# 后续单独做「全量转 UTF-8 + /utf-8」时再打开下面这行。
# add_compile_options(/utf-8)

# Win32 统一使用宽字符（对应旧 .vcxproj 的 <CharacterSet>Unicode</CharacterSet>）
add_compile_definitions(UNICODE _UNICODE)

# 保持与旧 MSBuild 相同的输出目录（Escape.rc 内嵌资源按 ..\Release\ 相对路径引用）。
# 只设 per-config 变量（不设 base），让 MSVC 多配置生成器输出到扁平 Release\（避免 Release\Release\ 嵌套）。
foreach(_cfg Debug Release RelWithDebInfo MinSizeRel)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_SOURCE_DIR}/Release")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_SOURCE_DIR}/Release")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${_cfg} "${CMAKE_SOURCE_DIR}/Release")
endforeach()

# ---- 依赖集中管理（vcpkg 清单 + FetchContent + vendored + 系统库） ----
include(cmake/Dependencies.cmake)

# ---- 子工程 ----
add_subdirectory(EscapeUI)
add_subdirectory(EscapeHooks)
add_subdirectory(Escape)
