# Escape：主程序（Win32 exe）

add_executable(Escape WIN32
    CAutoLock.cpp
    DriverLoader.cpp
    Escape.cpp
    App.cpp
    License/LicenseService.cpp
    License/EscapeUpdate.cpp
    JyUdpAttack.cpp
    KernelUtils.cpp
    Logger.cpp
    md5.cpp
    MD5Utils.cpp
    MemoryModule.cpp
    MsgCenter.cpp
    NetUtils.cpp
    NtHlp.cpp
    PathHelper.cpp
    RegHlp.cpp
    SettingHlp.cpp
    stdafx.cpp
    StringHlp.cpp
    StringSplit.cpp
    SysHlp.cpp
    TrainerWorker.cpp
    TxtUtils.cpp
    XUnzip.cpp
    XZip.cpp
    Escape.rc
)

target_include_directories(Escape PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/EscapeUI    # 供 Escape.rc 顶部 #include "EscapeUI.rc"
)

target_compile_definitions(Escape PRIVATE
    WIN32
    _WINDOWS
    CINTERFACE
    JTEXPORT
)

target_link_libraries(Escape PRIVATE
    EscapeUI
    KeygenSDK::KeygenSDK
    escape_win32
)

# Escape.rc 内嵌 Release\EscapeHooks.dll / sciter.zip / EscapeDriver.sys —— 先编 EscapeHooks
add_dependencies(Escape EscapeHooks)
