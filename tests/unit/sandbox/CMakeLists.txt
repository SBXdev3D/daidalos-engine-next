# The factory's controls (ADR-0076), its table over the shared game library's (ADR-0140).
dai_add_test(NAME daidalos_sandbox_tests
    SOURCES
        ControlsTests.cpp
        ${PROJECT_SOURCE_DIR}/apps/sandbox/src/Controls.cpp
    DEPS
        game)
target_include_directories(daidalos_sandbox_tests PRIVATE ${PROJECT_SOURCE_DIR}/apps/sandbox/src)
