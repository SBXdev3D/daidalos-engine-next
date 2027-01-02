# The manor's logic that needs no window (ADR-0144): its camera's spring arm and its body's turning. And its story
# (ADR-0166): the files its level gives to read, its four scenes and who they wake, against its text and its models.
# And its balance (ADR-0167): the house played through, as its level holds it, on both difficulties. And its first
# person (ADR-0177): the head's motion and the weapon's, as numbers. And its controls (ADR-0180): the gamepad's buttons
# for the inventory and the map. And its electric light (ADR-0183): the switches and the lights its level holds. And its
# progression (ADR-0208): every room needed on the way to the master. And its loose boards (ADR-0213). And the feet of
# its dead (ADR-0214), on their own models. And how its dead look (ADR-0227): no two alike near each other.
# And how they go down, crawl and get up (ADR-0229), on their own models. And her hands on a ladder (ADR-0240).
# And her face (ADR-0245): what it shows of her state, and that her model has all that it asks for.
dai_add_test(NAME daidalos_manor_tests
    SOURCES
        BalanceTests.cpp
        ControlsTests.cpp
        Dead.cpp
        Dead.hpp
        DownsTests.cpp
        FeetTests.cpp
        FirstPersonBodyTests.cpp
        FirstPersonTests.cpp
        FloorsTests.cpp
        HandsOnLadderTests.cpp
        HerFaceTests.cpp
        House.cpp
        House.hpp
        LightsTests.cpp
        LooksTests.cpp
        ProgressionTests.cpp
        SavesTests.cpp
        StoryTests.cpp
        ThirdPersonTests.cpp
    DEPS
        manor_game)
target_compile_definitions(daidalos_manor_tests PRIVATE DAI_PROJECT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets"
    DAI_TEST_SAVES_DIR="${PROJECT_SOURCE_DIR}/tests/assets/saves")
