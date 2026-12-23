include_guard(GLOBAL)

# The release archives (ADR-0038, ADR-0203), one for each product: the manor, the factory and the engine, which is its
# editor and tools. What `cmake --install --component <product>` and CPack put in each is listed here, besides the
# programs, which dai_add_app installs with their settings files. Everything sits at the archive's root, so a program
# finds assets/ beside its executable.
#
#   cmake --preset windows-msvc-shipping          # the games: no developer tools
#   cmake --build --preset windows-msvc-shipping
#   cpack --preset windows-msvc-manor             # build/packages/daidalos-manor-<version>-windows-x64.zip
#   cpack --preset windows-msvc-factory
#   cmake --preset windows-msvc-engine            # the editor: a developer build
#   cmake --build --preset windows-msvc-engine
#   cpack --preset windows-msvc-engine

# What every product holds: the licences, the fonts, the interface's texts, what the games share, and the credits
# every game shows (ADR-0166).
foreach(product IN ITEMS manor factory engine)
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE-MIT" "${PROJECT_SOURCE_DIR}/LICENSE-APACHE"
        DESTINATION . COMPONENT ${product})
    install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/Shared" "${PROJECT_SOURCE_DIR}/assets/Items"
                      "${PROJECT_SOURCE_DIR}/assets/Fonts" "${PROJECT_SOURCE_DIR}/assets/Text"
        DESTINATION assets COMPONENT ${product}
        PATTERN "Source" EXCLUDE)
    install(FILES "${PROJECT_SOURCE_DIR}/assets/credits.txt" DESTINATION assets COMPONENT ${product})
endforeach()

# What is each one's own. The copies the editor plays stay out, and so do the factory's texture sources: the level
# loads their KTX2 files (ADR-0046).
foreach(entry IN ITEMS "manor=Manor=manor" "factory=Factory=sandbox" "engine=Starter=editor")
    string(REPLACE "=" ";" entry "${entry}")
    list(GET entry 0 product)
    list(GET entry 1 assets)
    list(GET entry 2 app)
    install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/${assets}" DESTINATION assets COMPONENT ${product}
        PATTERN "Source" EXCLUDE
        PATTERN "*.play.level.json" EXCLUDE)
    install(FILES "${PROJECT_SOURCE_DIR}/apps/${app}/package/README.txt" DESTINATION . COMPONENT ${product})
endforeach()

# The licences of the libraries that vcpkg built. Notices of the libraries the archive does not use, such
# as GoogleTest, come along: one more notice is harmless, a missing one is not. vcpkg's own CMake helper
# ports are left out.
if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
    file(GLOB notices "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/*/copyright")
    foreach(notice IN LISTS notices)
        cmake_path(GET notice PARENT_PATH package_dir)
        cmake_path(GET package_dir FILENAME package)
        if(package MATCHES "^vcpkg-")
            continue()
        endif()
        foreach(product IN ITEMS manor factory engine)
            install(FILES "${notice}" DESTINATION THIRD_PARTY_NOTICES RENAME "${package}.txt" COMPONENT ${product})
        endforeach()
    endforeach()
endif()

if(WIN32)
    set(CPACK_DAI_SYSTEM "windows-x64")
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_DAI_SYSTEM "linux-x64")
    set(CPACK_GENERATOR "TGZ")
endif()

set(CPACK_PACKAGE_NAME "daidalos-engine-next")
set(CPACK_PACKAGE_VENDOR "Daidalos Engine Next")
set(CPACK_STRIP_FILES ON)
# Read each time CPack runs: it takes the product from the package preset.
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/PackageProduct.cmake")
include(CPack)
