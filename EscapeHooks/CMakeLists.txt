# EscapeHooks：DLL（注入极域、Hook 窗口/消息）

add_library(EscapeHooks SHARED
    dllmain.cpp
    EscapeHooks.cpp
    stdafx.cpp
    StringHlp.cpp
    StringSplit.cpp
    EscapeHooks.rc
)

target_include_directories(EscapeHooks PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(EscapeHooks PRIVATE
    ESCAPEHOOKS_EXPORTS
    _WINDOWS
    _USRDLL
)

target_link_libraries(EscapeHooks PRIVATE
    disasm
    mhook
    escape_win32
)
