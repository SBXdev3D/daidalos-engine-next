# The factory's controls (ADR-0076), its table over the shared game library's (ADR-0140), where shots land
# (ADR-0146), the zombies' breeds (ADR-0149), what the player does with the inventory (ADR-0150), the difficulties
# and the counting of a playthrough (ADR-0167), the weapon put away and held (ADR-0188, ADR-0191),
# and the grab (ADR-0222), against the game's library.
dai_add_test(NAME daidalos_sandbox_tests
    SOURCES
        AimAssistTests.cpp
        BalanceTests.cpp
        BreedsTests.cpp
        ControlsTests.cpp
        GrabTests.cpp
        HolsterTests.cpp
        HouseEventsTests.cpp
        HudTests.cpp
        MovementTests.cpp
        PlayerItemsTests.cpp
        RunsTests.cpp
        WoundsTests.cpp
    DEPS
        sandbox_game)
