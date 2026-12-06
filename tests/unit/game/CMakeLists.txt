# The shared game library's logic that needs no window (ADR-0140): the flashlight's beam (ADR-0058), controls
# bound from any game's table (ADR-0076), the credits (ADR-0166), and the house's mind (ADR-0194).
dai_add_test(NAME daidalos_game_tests
    SOURCES
        ControlsTests.cpp
        CreditsTests.cpp
        FlashlightTests.cpp
        HouseTests.cpp
        InterfaceTests.cpp
    DEPS
        game)
target_compile_definitions(daidalos_game_tests PRIVATE DAI_PROJECT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
