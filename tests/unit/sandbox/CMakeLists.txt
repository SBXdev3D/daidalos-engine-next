# The factory's controls (ADR-0076), its table over the shared game library's (ADR-0140), where shots land
# (ADR-0146), the zombies' breeds (ADR-0149) and the inventory (ADR-0150) the map (ADR-0151) and the puzzles (ADR-0153),
# the difficulties and the counting of a playthrough (ADR-0167), the weapon put away and held (ADR-0188, ADR-0191),
# against the game's library.
dai_add_test(NAME daidalos_sandbox_tests
    SOURCES
        AimAssistTests.cpp
        BalanceTests.cpp
        BreedsTests.cpp
        ControlsTests.cpp
        FilesTests.cpp
        HolsterTests.cpp
        HouseEventsTests.cpp
        HudTests.cpp
        InventoryTests.cpp
        MapTests.cpp
        MovementTests.cpp
        PlayerItemsTests.cpp
        PuzzlesTests.cpp
        UseTests.cpp
        WoundsTests.cpp
    DEPS
        sandbox_game)
# The items' models are looked for where the games load them from (ADR-0181).
target_compile_definitions(daidalos_sandbox_tests PRIVATE DAI_PROJECT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
