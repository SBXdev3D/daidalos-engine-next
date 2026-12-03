# The factory's controls (ADR-0076), its table over the shared game library's (ADR-0140), where shots land
# (ADR-0146), the zombies' breeds (ADR-0149) and the inventory (ADR-0150) the map (ADR-0151) and the puzzles (ADR-0153), against the game's library.
dai_add_test(NAME daidalos_sandbox_tests
    SOURCES
        BreedsTests.cpp
        ControlsTests.cpp
        FilesTests.cpp
        InventoryTests.cpp
        MapTests.cpp
        PlayerItemsTests.cpp
        PuzzlesTests.cpp
        WoundsTests.cpp
    DEPS
        sandbox_game)
