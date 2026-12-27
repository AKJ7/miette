# vcpkg overlay port of `miette`, built from this checkout. It needs the port of `result`, which a checkout of
# https://github.com/AKJ7/result has:
#
#   vcpkg install miette --overlay-ports=<checkout>/ports --overlay-ports=<checkout of result>/ports

set(SOURCE_PATH "${CMAKE_CURRENT_LIST_DIR}/../..")

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DMIETTE_BUILD_TESTS=OFF
        -DMIETTE_BUILD_EXAMPLES=OFF
        -DMIETTE_BUILD_BENCHMARKS=OFF
        -DMIETTE_INSTALL=ON
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/miette)
vcpkg_copy_pdbs()

file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
    "${CURRENT_PACKAGES_DIR}/share/doc")
vcpkg_install_copyright(FILE_LIST
    "${SOURCE_PATH}/LICENSE" "${SOURCE_PATH}/LICENSE-miette" "${SOURCE_PATH}/LICENSE-third-party")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
