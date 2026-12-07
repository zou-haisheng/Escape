cmake_minimum_required(VERSION 3.25)
project(EscapeKeygenSmoke LANGUAGES CXX)

set(KEYGENSDK_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(KEYGENSDK_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(KEYGENSDK_BUILD_C_API_EXAMPLE OFF CACHE BOOL "" FORCE)

add_subdirectory("D:/Project/Escape/third_party/KeygenSDK-src" keygen-sdk-build)

add_executable(KeygenSDKSmoke smoke.cpp)
target_link_libraries(KeygenSDKSmoke PRIVATE KeygenSDK::KeygenSDK)

add_executable(KeygenSDKKeycheck keycheck.cpp)
target_link_libraries(KeygenSDKKeycheck PRIVATE KeygenSDK::KeygenSDK)

add_executable(KeygenSDKActcheck actcheck.cpp)
target_link_libraries(KeygenSDKActcheck PRIVATE KeygenSDK::KeygenSDK)

add_executable(KeygenSDKActcheck2 actcheck2.cpp)
target_link_libraries(KeygenSDKActcheck2 PRIVATE KeygenSDK::KeygenSDK)

add_executable(KeygenSDKRenewcheck renewcheck.cpp)
target_link_libraries(KeygenSDKRenewcheck PRIVATE KeygenSDK::KeygenSDK)

add_executable(KeygenSDKUpdatecheck updatecheck.cpp)
target_link_libraries(KeygenSDKUpdatecheck PRIVATE KeygenSDK::KeygenSDK)
