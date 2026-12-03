# The Manor (docs/proposals/manor.md), a third-person survival horror demo, as rules of the shared game shell
# (ADR-0140). The editor plays the manor's levels with them.
add_library(manor_game STATIC
    src/Manor.cpp
    src/Manor.hpp
    src/ThirdPerson.cpp
    src/ThirdPerson.hpp)
target_include_directories(manor_game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
# The manor's rules still build on the factory's doors, keys, pickups and monsters (ADR-0144).
target_link_libraries(manor_game PUBLIC game sandbox_game)
set_target_properties(manor_game PROPERTIES FOLDER "apps")
dai_configure_target(manor_game)

dai_add_app(NAME manor
    SOURCES
        src/Main.cpp
    DEPS
        manor_game
    CONFIG
        manor.cfg)

install(DIRECTORY "${PROJECT_SOURCE_DIR}/assets/Manor" DESTINATION assets)

# The grey-box house (ADR-0141) and the test room, each played for a few seconds with the validation layers on, as the
# sandbox's scenes are (ADR-0074). A logged error or a crash fails the test.
foreach(entry IN ITEMS "house=Manor/Manor.level.json" "test-room=Manor/TestRoom.level.json")
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 scene)
    add_test(NAME manor.smoke.${name}
             COMMAND manor +renderer.validation true +manor.menu false +manor.frames 150 +manor.scene "${scene}"
             WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
    set_tests_properties(manor.smoke.${name} PROPERTIES
        LABELS smoke RUN_SERIAL TRUE TIMEOUT 300
        FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
endforeach()
# The boss (ADR-0165): started inside the chapel's trigger, its sequence must hold the door and wake him, and he must
# be drawn, with his sacs, without an error.
add_test(NAME manor.smoke.boss
         COMMAND manor +renderer.validation true +manor.menu false +manor.frames 300 +sandbox.start "0 -2.9 -37.6 0 0"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.boss PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT 300
    PASS_REGULAR_EXPRESSION "'wake boss' wakes 1 creature"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The first of the dead (ADR-0166): started inside the hall's trigger, its scene must get up who lies there.
add_test(NAME manor.smoke.first
         COMMAND manor +renderer.validation true +manor.menu false +manor.frames 300 +sandbox.start "0 1.6 -2.2 0 0"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.first PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT 300
    PASS_REGULAR_EXPRESSION "One that lay at .* gets up"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A game saved on the hard difficulty, then gone on with (ADR-0167): the level is built again for the save's
# difficulty, whatever is asked for. The saves go under the build, away from a player's own.
add_test(NAME manor.smoke.save
         COMMAND manor +renderer.validation true +manor.menu false +manor.frames 200 +manor.difficulty hard
                 +sandbox.checkpoint_after 1 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.save PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT 300 FIXTURES_SETUP manor_save
    PASS_REGULAR_EXPRESSION "Saved the checkpoint, on the hard difficulty"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A new game on the hard difficulty, as the menu starts one: the level, first built for the normal one, is built
# again, and the opening plays in it.
add_test(NAME manor.smoke.new-game
         COMMAND manor +renderer.validation true +manor.menu false +manor.frames 150 +manor.new_game hard
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.new-game PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT 300
    PASS_REGULAR_EXPRESSION "A new game on the 'hard' difficulty: its level was built again"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
add_test(NAME manor.smoke.continue
         COMMAND manor +renderer.validation true +manor.menu false +manor.frames 150 +manor.difficulty normal
                 +manor.continue true +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.continue PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT 300 FIXTURES_REQUIRED manor_save
    PASS_REGULAR_EXPRESSION "Going on from a save made on the hard difficulty"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# Aiming, which no input reaches in a test: the aim held by a setting (ADR-0145).
add_test(NAME manor.smoke.aiming
         COMMAND manor +renderer.validation true +manor.menu false +manor.frames 150 +manor.hold_aim true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.aiming PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT 300
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
