vcpkg_from_git(
    OUT_SOURCE_PATH SOURCE_PATH
    URL https://github.com/zou-haisheng/KeygenSDK.git
    REF 580edf818d1886f7b136351d15f81fbd87b8d637
    FETCH_REF v1.1.0
    HEAD_REF master
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DKEYGENSDK_BUILD_EXAMPLE=OFF
        -DKEYGENSDK_BUILD_C_API_EXAMPLE=OFF
        -DKEYGENSDK_BUILD_TESTS=OFF
        -DKEYGENSDK_BUILD_UPDATE_EXAMPLE=OFF
        -DKEYGENSDK_BUILD_C_API_UPDATE_EXAMPLE=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/KeygenSDK)
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
