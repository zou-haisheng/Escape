cmake_minimum_required(VERSION 3.25)

project(KeygenSDK
    VERSION 1.1.0
    LANGUAGES CXX
)

option(KEYGENSDK_BUILD_TESTS "Build KeygenSDK tests" ON)
option(KEYGENSDK_BUILD_EXAMPLE "Build basic example" ON)
option(KEYGENSDK_BUILD_SHARED "Build KeygenSDK as a shared library" OFF)
option(KEYGENSDK_BUILD_C_API "Build the KeygenSDK C ABI bridge" ON)
option(KEYGENSDK_BUILD_C_API_EXAMPLE "Build the C ABI bridge example" OFF)
option(KEYGENSDK_BUILD_UPDATE_EXAMPLE "Build the Distribute update example" OFF)
option(KEYGENSDK_BUILD_C_API_UPDATE_EXAMPLE "Build the C ABI update example" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(KEYGENSDK_LIBRARY_TYPE STATIC)
if(KEYGENSDK_BUILD_SHARED)
    set(KEYGENSDK_LIBRARY_TYPE SHARED)
endif()

if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(KEYGENSDK_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
        CACHE STRING "MSVC runtime library (default /MD; /MT: MultiThreaded$<$<CONFIG:Debug>:Debug>)")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "${KEYGENSDK_MSVC_RUNTIME_LIBRARY}")
endif()

find_package(nlohmann_json CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

add_library(KeygenSDK ${KEYGENSDK_LIBRARY_TYPE}
    src/Client.cpp
    src/WinHttpClient.cpp
    src/MachineIdentity.cpp
    src/MachineFileVerifier.cpp
    src/LocalLicenseSerialization.cpp
    src/FileLocalLicenseStore.cpp
    src/LocalDataProtection.cpp
    src/UpdateClient.cpp
    src/UpdateVerifier.cpp
)

if(KEYGENSDK_BUILD_C_API)
    target_sources(KeygenSDK PRIVATE src/CApi.cpp)
    if(KEYGENSDK_BUILD_SHARED)
        target_compile_definitions(KeygenSDK PRIVATE KEYGENSDK_C_API_SHARED KEYGENSDK_C_API_EXPORTS)
        target_compile_definitions(KeygenSDK INTERFACE KEYGENSDK_C_API_SHARED)
    endif()
endif()

add_library(KeygenSDK::KeygenSDK ALIAS KeygenSDK)

target_compile_features(KeygenSDK PUBLIC cxx_std_20)

target_include_directories(KeygenSDK
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(
    KeygenSDK
    PRIVATE
        winhttp
        nlohmann_json::nlohmann_json
        OpenSSL::Crypto
        Crypt32
)

if(WIN32)
    target_link_libraries(KeygenSDK PRIVATE bcrypt advapi32)
endif()

if(MSVC)
    target_compile_options(KeygenSDK PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(KeygenSDK PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS KeygenSDK
    EXPORT KeygenSDKTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    PATTERN "keygensdk_c.h" EXCLUDE)

if(KEYGENSDK_BUILD_C_API)
    install(FILES include/KeygenSDK/keygensdk_c.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/KeygenSDK)
endif()

install(EXPORT KeygenSDKTargets
    FILE KeygenSDKTargets.cmake
    NAMESPACE KeygenSDK::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/KeygenSDK
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/KeygenSDKConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/KeygenSDKConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/KeygenSDK
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/KeygenSDKConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/KeygenSDKConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/KeygenSDKConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/KeygenSDK
)

if(KEYGENSDK_BUILD_TESTS)
    enable_testing()
    add_executable(KeygenSDKTests
        tests/test_client.cpp
        tests/test_local_license_store.cpp
        tests/test_local_license_serialization.cpp
        tests/test_file_local_license_store.cpp
        tests/test_local_data_protection.cpp
        tests/test_machine_file_verifier.cpp
        tests/test_update.cpp
        tests/test_update_verifier.cpp
    )
    if(KEYGENSDK_BUILD_C_API)
        target_sources(KeygenSDKTests PRIVATE tests/test_c_api.cpp)
        target_compile_definitions(KeygenSDKTests PRIVATE KEYGENSDK_TEST_C_API)
    endif()
    target_link_libraries(
        KeygenSDKTests
        PRIVATE
            KeygenSDK::KeygenSDK
            nlohmann_json::nlohmann_json
            OpenSSL::Crypto
    )
    if(MSVC)
        # Keep `assert` active in Release builds (otherwise tests would silently pass).
        target_compile_options(KeygenSDKTests PRIVATE $<$<CONFIG:Release>:/UNDEBUG>)
    endif()
    add_test(NAME KeygenSDKTests COMMAND KeygenSDKTests)
    set_tests_properties(KeygenSDKTests PROPERTIES TIMEOUT 180)
endif()

if(KEYGENSDK_BUILD_EXAMPLE)
    add_executable(KeygenSDKBasicExample examples/basic/main.cpp)
    target_link_libraries(KeygenSDKBasicExample PRIVATE KeygenSDK::KeygenSDK)
endif()

if(KEYGENSDK_BUILD_C_API AND KEYGENSDK_BUILD_C_API_EXAMPLE)
    enable_language(C)
    add_executable(KeygenSDKCApiExample examples/c_api/main.c)
    target_link_libraries(KeygenSDKCApiExample PRIVATE KeygenSDK::KeygenSDK)
endif()

if(KEYGENSDK_BUILD_UPDATE_EXAMPLE)
    add_executable(KeygenSDKUpdateExample examples/update/main.cpp)
    target_link_libraries(KeygenSDKUpdateExample PRIVATE KeygenSDK::KeygenSDK)
endif()

if(KEYGENSDK_BUILD_C_API AND KEYGENSDK_BUILD_C_API_UPDATE_EXAMPLE)
    enable_language(C)
    add_executable(KeygenSDKCApiUpdateExample examples/c_api_update/main.c)
    target_link_libraries(KeygenSDKCApiUpdateExample PRIVATE KeygenSDK::KeygenSDK)
endif()
