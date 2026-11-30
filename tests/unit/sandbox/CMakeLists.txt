# The factory's controls (ADR-0076), its table over the shared game library's (ADR-0140), and where shots land
# (ADR-0146), and the zombies' breeds (ADR-0149).
dai_add_test(NAME daidalos_sandbox_tests
    SOURCES
        BreedsTests.cpp
        ControlsTests.cpp
        WoundsTests.cpp
        ${PROJECT_SOURCE_DIR}/apps/sandbox/src/Breeds.cpp
        ${PROJECT_SOURCE_DIR}/apps/sandbox/src/Controls.cpp
        ${PROJECT_SOURCE_DIR}/apps/sandbox/src/Wounds.cpp
    DEPS
        game)
target_include_directories(daidalos_sandbox_tests PRIVATE ${PROJECT_SOURCE_DIR}/apps/sandbox/src)
