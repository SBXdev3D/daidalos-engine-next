# The manor's logic that needs no window (ADR-0144): its camera's spring arm and its body's turning. And its story
# (ADR-0166): the files its level gives to read, its four scenes and who they wake, against its text and its models.
# And its balance (ADR-0167): the house played through, as its level holds it, on both difficulties.
dai_add_test(NAME daidalos_manor_tests
    SOURCES
        BalanceTests.cpp
        StoryTests.cpp
        ThirdPersonTests.cpp
    DEPS
        manor_game)
target_compile_definitions(daidalos_manor_tests PRIVATE DAI_PROJECT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
