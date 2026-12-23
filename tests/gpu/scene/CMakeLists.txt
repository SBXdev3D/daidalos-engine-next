dai_add_test(NAME daidalos_scene_gpu_tests
    SOURCES
        ../GpuRequirement.hpp
        AssetLibraryTests.cpp
        LevelInstanceTests.cpp
        SceneTests.cpp
    DEPS
        daidalos::app)
target_include_directories(daidalos_scene_gpu_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_definitions(daidalos_scene_gpu_tests PRIVATE DAI_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/tests/assets"
    DAI_PROJECT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
