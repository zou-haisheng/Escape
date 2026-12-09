# EscapeUI：静态库（Sciter UI + 窗口/设置/攻击等界面代码）
# 注意：.rc 资源不在这里编，而是由 Escape.rc 顶部 `#include "EscapeUI.rc"` 统一内嵌进 Escape.exe。

add_library(EscapeUI STATIC
    AttackWindow.cpp
    BugReportWindow.cpp
    CommonWindow.cpp
    ConfigWindow.cpp
    HelpWindow.cpp
    EscapeUI.cpp
    MainWindow.cpp
    ScanIPWindow.cpp
    stdafx.cpp
    UpdaterWindow.cpp
)

target_include_directories(EscapeUI PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(EscapeUI PRIVATE
    EscapeUI_EXPORTS
    _WINDOWS
    _USRDLL
)

target_link_libraries(EscapeUI PUBLIC
    sciter
    escape_win32
)
