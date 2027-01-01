# The shared game library's logic that needs no window (ADR-0140): the flashlight's beam (ADR-0058), controls
# bound from any game's table (ADR-0076), the credits (ADR-0166), the house's mind (ADR-0194), and what an
# explorer carries and uses (ADR-0202): the inventory (ADR-0150), the map (ADR-0151), the puzzles (ADR-0153), the files
# (ADR-0166), the action button (ADR-0180), the doors' locks (ADR-0208) the floors that creak (ADR-0213) and
# the fuses (ADR-0216), and what is too heavy to lift (ADR-0239), and the ladders (ADR-0240). The items' models are looked for where the games load them from (ADR-0181).
dai_add_test(NAME daidalos_game_tests
    SOURCES
        BodyTests.cpp
        CarrierTests.cpp
        ControlsTests.cpp
        CreakingFloorsTests.cpp
        CreditsTests.cpp
        DoorsTests.cpp
        FilesTests.cpp
        FlashlightTests.cpp
        FuseBoxTests.cpp
        HeavyThingsTests.cpp
        HouseTests.cpp
        InterfaceTests.cpp
        InventoryTests.cpp
        LaddersTests.cpp
        LiftsTests.cpp
        MapTests.cpp
        PlaytestTests.cpp
        PuzzlesTests.cpp
        RemarksTests.cpp
        SavesTests.cpp
        UseTests.cpp
        WalkerTests.cpp
    DEPS
        game)
target_compile_definitions(daidalos_game_tests PRIVATE DAI_PROJECT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
