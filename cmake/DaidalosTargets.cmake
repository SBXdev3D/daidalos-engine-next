include_guard(GLOBAL)

# Compiler settings shared by every engine module, application and test.
# Third-party code is not affected: these options are applied per target.
function(dai_configure_target target)
    if(MSVC)
        # C5038: members initialized in another order than declared, which once left the sounds without a root.
        target_compile_options(${target} PRIVATE /W4 /w15038 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor)
        if(DAI_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
        # Optimized builds keep their debug information too, in a PDB beside each executable, so that crash
        # reports name functions and lines (ADR-0080). /Z7 puts it in the objects; the linker gathers it. The
        # archive installs executables only: PDBs ship as a separate artifact.
        target_compile_options(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/Z7>)
        target_link_options(${target} PRIVATE "$<$<NOT:$<CONFIG:Debug>>:/DEBUG:FULL;/OPT:REF;/OPT:ICF>")
    else()
        # Designated initializers leave fields out on purpose, which is how Vulkan structures are filled.
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion
            -Wno-missing-field-initializers)
        if(DAI_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
    dai_copy_sanitizer_runtime(${target})
endfunction()

# Engine module: a static library named daidalos_<NAME>, used as daidalos::<NAME>.
# Public headers live in include/daidalos/<NAME>/, private code in src/.
#
#   dai_add_module(NAME core
#       SOURCES ...
#       PUBLIC_DEPS ...      # needed by users of the public headers
#       PRIVATE_DEPS ...)    # implementation only
function(dai_add_module)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "NAME" "SOURCES;PUBLIC_DEPS;PRIVATE_DEPS")
    set(target daidalos_${ARG_NAME})

    add_library(${target} STATIC ${ARG_SOURCES})
    add_library(daidalos::${ARG_NAME} ALIAS ${target})
    target_include_directories(${target}
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(${target} PUBLIC ${ARG_PUBLIC_DEPS} PRIVATE ${ARG_PRIVATE_DEPS})
    set_target_properties(${target} PROPERTIES FOLDER "engine")
    dai_configure_target(${target})
endfunction()

# Executable in apps/.
#
# The engine's settings file, config/daidalos.cfg, goes next to the executable, and so do the CONFIG
# files of the game. Each is copied once and left alone after that: it is the player's.
# The executable and the same files are installed at the root of the release archive of PRODUCT (ADR-0203).
# PACKAGE_CONFIG replaces, in the archive, the CONFIG file of the same name.
function(dai_add_app)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "NAME;PRODUCT;PACKAGE_CONFIG" "SOURCES;DEPS;CONFIG")
    if(NOT ARG_PRODUCT)
        set(ARG_PRODUCT ${ARG_NAME}) # In no archive until DaidalosPackaging.cmake has a product of that name.
    endif()

    add_executable(${ARG_NAME} ${ARG_SOURCES})
    target_link_libraries(${ARG_NAME} PRIVATE ${ARG_DEPS})
    target_compile_definitions(${ARG_NAME} PRIVATE DAI_VERSION="${PROJECT_VERSION}")
    set_target_properties(${ARG_NAME} PROPERTIES FOLDER "apps")
    dai_configure_target(${ARG_NAME})
    install(TARGETS ${ARG_NAME} RUNTIME DESTINATION . COMPONENT ${ARG_PRODUCT})
    foreach(config IN ITEMS "${PROJECT_SOURCE_DIR}/config/daidalos.cfg" ${ARG_CONFIG})
        cmake_path(ABSOLUTE_PATH config BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
        cmake_path(GET config FILENAME config_name)
        add_custom_command(TARGET ${ARG_NAME} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -DSOURCE=${config} -DDESTINATION=$<TARGET_FILE_DIR:${ARG_NAME}>/${config_name}
                -P "${PROJECT_SOURCE_DIR}/cmake/CopyIfMissing.cmake"
            VERBATIM)
        if(ARG_PACKAGE_CONFIG)
            cmake_path(ABSOLUTE_PATH ARG_PACKAGE_CONFIG BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                OUTPUT_VARIABLE package_config)
            cmake_path(GET package_config FILENAME package_config_name)
            if(package_config_name STREQUAL config_name)
                set(config "${package_config}")
            endif()
        endif()
        install(FILES "${config}" DESTINATION . COMPONENT ${ARG_PRODUCT})
    endforeach()
endfunction()

# GoogleTest executable registered with CTest. Tests are discovered when CTest runs,
# so a test binary that cannot start fails the test run instead of the build.
function(dai_add_test)
    cmake_parse_arguments(PARSE_ARGV 0 ARG "" "NAME" "SOURCES;DEPS")

    add_executable(${ARG_NAME} ${ARG_SOURCES})
    target_link_libraries(${ARG_NAME} PRIVATE ${ARG_DEPS} GTest::gtest GTest::gtest_main)
    set_target_properties(${ARG_NAME} PROPERTIES FOLDER "tests")
    dai_configure_target(${ARG_NAME})
    # Where a test writes its files: under the build, not in the system's temporary directory, which anyone can write to.
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/output")
    target_compile_definitions(${ARG_NAME} PRIVATE DAI_TEST_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/output")
    gtest_discover_tests(${ARG_NAME} DISCOVERY_MODE PRE_TEST)
endfunction()
