# The Manor (docs/proposals/manor.md), a survival horror demo in first person (ADR-0177), as rules of the shared game
# shell (ADR-0140). The editor plays the manor's levels with them.
add_library(manor_game STATIC
    src/Manor.cpp
    src/Manor.hpp
    src/FirstPerson.cpp
    src/FirstPerson.hpp
    src/FirstPersonBody.cpp
    src/FirstPersonBody.hpp
    src/HandReach.cpp
    src/HandReach.hpp
    src/HandsOnLadder.cpp
    src/HerFace.cpp
    src/HandsOnLadder.hpp
    src/HerFace.hpp
    src/Actions.hpp
    src/ThirdPerson.cpp
    src/ThirdPerson.hpp)
target_include_directories(manor_game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
# The manor's rules still build on the factory's doors, keys, pickups and monsters (ADR-0144).
target_link_libraries(manor_game PUBLIC game sandbox_game)
set_target_properties(manor_game PROPERTIES FOLDER "apps")
dai_configure_target(manor_game)

dai_add_app(NAME manor PRODUCT manor
    SOURCES
        src/Main.cpp
    DEPS
        manor_game
    CONFIG
        manor.cfg)

# The grey-box house (ADR-0141) and the test room, each played for a few seconds with the validation layers on, as the
# sandbox's scenes are (ADR-0074). A logged error or a crash fails the test.
foreach(entry IN ITEMS "house=Manor/Manor.level.json" "test-room=Manor/TestRoom.level.json")
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 scene)
    add_test(NAME manor.smoke.${name}
             COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 150 +manor.scene "${scene}"
             WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
    set_tests_properties(manor.smoke.${name} PROPERTIES
        LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
        FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
endforeach()
# The boss (ADR-0165): started inside the chapel's trigger, its sequence must hold the door and wake him, and he must
# be drawn, with his sacs, without an error.
add_test(NAME manor.smoke.boss
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 300 +sandbox.start "0 -2.9 -37.6 0 0"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.boss PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "'wake boss' wakes 1 creature"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# Two ladders (ADR-0220), a mannequin climbing each: the leaning one is climbed to the floor at its top.
add_test(NAME manor.smoke.ladders
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 900
                 +manor.scene "Manor/LadderGallery.level.json"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.ladders PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "Climbed 'Library ladder' to its top"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# Her climb (ADR-0240): up the iron ladder, and back down it by its rails.
add_test(NAME manor.smoke.climb
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7
                 +manor.scene "Manor/LadderGallery.level.json" +sandbox.start "2.3 1.6 0.9 0 -14"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/climb.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.climb PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "Slides down the ladder"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# One of the dead catches her ankle from under the ladder (ADR-0243): she kicks free with a button held.
add_test(NAME manor.smoke.ankle
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7 +input.hold_to_escape true
                 +manor.scene "Manor/AnkleGallery.level.json" +sandbox.start "2.3 1.6 0.9 0 -14"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/ankle.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.ankle PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "catches her ankle.*The player shakes free"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# Her body before a looking glass (ADR-0243): she walks to it, and looks down at herself.
add_test(NAME manor.smoke.mirror
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7
                 +manor.scene "Manor/MirrorGallery.level.json" +sandbox.start "0 1.6 3.0 0 0"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/mirror.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.mirror PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "input.script: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|No flashlight to wear|Validation Error")
# One of the dead, felled with its head on (ADR-0221): shot in the body until it falls, it gets up from where it lies.
add_test(NAME manor.smoke.fallen
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7
                 +manor.scene "Manor/FallenGallery.level.json" +sandbox.start "0 1.6 2.9 0 -7"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/fallen.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.fallen PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "One that fell gets up again"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A head that shots burst (ADR-0232): the test room's target loses a forearm, then its head.
add_test(NAME manor.smoke.headshot
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7 +manor.frames 150
                 +manor.scene "Manor/TestRoom.level.json" +manor.sequence "Manor/Sequences/sever_test.sequence.json"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.headshot PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "The head of a zombie bursts"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# One of the dead lunges and takes hold of her (ADR-0222): she shakes it off with a button held.
add_test(NAME manor.smoke.grab
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7 +input.hold_to_escape true
                 +manor.scene "Manor/GrabGallery.level.json" +sandbox.start "0 1.6 1.2 0 0"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/grab.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.grab PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "The player shakes free"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The house acts (ADR-0223): blood runs down the wall behind her, a chandelier sways, the lights falter.
add_test(NAME manor.smoke.acts
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7 +house.restless true
                 +manor.scene "Manor/HouseGallery.level.json" +sandbox.start "0 1.6 1.2 0 0"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/acts.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.acts PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "House bleeds"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# One of the dead behind a shut door hears her (ADR-0222): it bangs on it until it gives.
add_test(NAME manor.smoke.door
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7
                 +manor.scene "Manor/DoorGallery.level.json" +sandbox.start "0.2 1.6 2.6 0 0"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/door.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.door PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "A door gives at"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# One of the dead takes every way off the navigation mesh to her (ADR-0224), over a balcony, through a window and a vent,
# and up a ladder.
add_test(NAME manor.smoke.ways
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7
                 +manor.scene "Manor/WaysGallery.level.json" +sandbox.start "0 4.6 4.6 0 -15"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/ways.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.ways PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION
        "takes 'Balcony drop'[^`]*takes 'Window'[^`]*takes 'Vent'[^`]*takes 'Iron ladder'[^`]*off the ladder, at its top"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# One of the dead walks a chair out of its way, goes round a crate, and pushes shut a door that stands open across the
# corridor (ADR-0225).
add_test(NAME manor.smoke.push
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.seed 7
                 +manor.scene "Manor/PushGallery.level.json" +sandbox.start "-2.7 1.6 0.55 -90 -8"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/push.input" +input.script_quit true
                 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.push PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "the dead pushes 'Chair[^`]*the dead pushes a door shut"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The first of the dead (ADR-0166): started inside the hall's trigger, its scene must shut the front door behind
# her for good, get up who lies there, and have her draw the weapon she came in with put away (ADR-0188), in that
# order.
add_test(NAME manor.smoke.first
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 900 +sandbox.start "0 1.6 -2.2 0 0"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.first PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION
        "'Door Front court - Entrance hall' are held shut[^`]*One that lay at [^`]* gets up[^`]*weapon put away is drawn"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A game saved on the hard difficulty, then gone on with (ADR-0167): the level is built again for the save's
# difficulty, whatever is asked for. The saves go under the build, away from a player's own.
add_test(NAME manor.smoke.save
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 200 +manor.difficulty hard
                 +sandbox.checkpoint_after 1 +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.save PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT} FIXTURES_SETUP manor_save
    PASS_REGULAR_EXPRESSION "Saved the checkpoint, on the hard difficulty"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A new game on the hard difficulty, as the menu starts one: the level, first built for the normal one, is built
# again, and the opening plays in it. The game must go on there (ADR-0189: it is built paused): a short input script,
# whose clock runs only while the game does, must play to its end.
add_test(NAME manor.smoke.new-game
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.new_game hard
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/wait.input" +input.script_quit true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.new-game PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "A new game on the 'hard' difficulty: its level was built again[^`]*input.script: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The game as it starts (ADR-0191): the main menu over its picture, with no level, and a new game begun from it,
# whose level is built then, opens and goes on.
add_test(NAME manor.smoke.menu
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.calibrated true +manor.new_game hard
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/wait.input" +input.script_quit true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.menu PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "The main menu over its picture[^`]*A new game on the 'hard' difficulty: its level was built[^`]*input.script: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
add_test(NAME manor.smoke.continue
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 150 +manor.difficulty normal
                 +manor.continue true +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.continue PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT} FIXTURES_REQUIRED manor_save
    PASS_REGULAR_EXPRESSION "Going on from a save made on the hard difficulty"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A game saved by 0.1.0, kept as it was, goes on in the house as it is now (ADR-0204), with a place for all it says.
configure_file("${PROJECT_SOURCE_DIR}/tests/assets/saves/manor-0.1.0.save"
               "${CMAKE_CURRENT_BINARY_DIR}/smoke-old-saves/saves/manor/checkpoint.save" COPYONLY)
add_test(NAME manor.smoke.old-save
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 150
                 +manor.continue true +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-old-saves"
                 +run.record "${CMAKE_CURRENT_BINARY_DIR}/smoke-runs/house.run"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.old-save PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "Going on from a save made on the hard difficulty"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error|cannot be gone on from|with no place in this level")
# Aiming with the aim held by a setting (ADR-0145), in the house: through her eyes, and from behind her as
# manor.third_person still plays it (ADR-0177).
add_test(NAME manor.smoke.aiming
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 150 +manor.hold_aim true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
add_test(NAME manor.smoke.third-person
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.frames 150 +manor.hold_aim true
                 +manor.third_person true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.aiming manor.smoke.third-person PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The first person's moves (ADR-0177), played by an input script in the test room: a walk, a run, a jump, a crouch,
# the sights, shots, a reload and the quick turn. The run ends with the script.
add_test(NAME manor.smoke.moves
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.scene "Manor/TestRoom.level.json"
                 +manor.give "handgun_ammo:15" +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/moves.input"
                 +input.script_quit true +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
                 +run.record "${CMAKE_CURRENT_BINARY_DIR}/smoke-runs/moves.run"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.moves PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "input.script: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The inventory (ADR-0184), played by an input script that goes on while the screen holds the game: a row more by a
# pouch, the items' models in their slots, an item's actions, its inspection, and the game again.
add_test(NAME manor.smoke.inventory
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.scene "Manor/TestRoom.level.json"
                 +manor.give "first_aid,key.raven,ink_ribbon:2,rifle,pouch"
                 +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/inventory.input" +input.script_in_pauses true
                 +input.script_quit true +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-saves"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.inventory PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "input.script: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The bot (ADR-0209): plays the house whole through the keys and the mouse, one frame drawn in 600, and quits. Every room
# must be come to, and everything there is to take, to read, to solve and to open be had, from the front door to the way
# out. What it could not do is said as errors.
add_test(NAME manor.smoke.bot
         COMMAND manor ${DAI_SMOKE_ARGS} +renderer.validation true +manor.menu false +manor.bot true +manor.seed 7
                 +playtest.record true +game.save_directory "${CMAKE_CURRENT_BINARY_DIR}/smoke-bot"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
set_tests_properties(manor.smoke.bot PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "the level can be walked whole"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# Runs played again (ADR-0205): the house gone on from a save, and the first person's moves, recorded by the tests above.
# Every second of the game, where everything is and what a save would keep must be as they were.
foreach(entry IN ITEMS "house=manor.smoke.old-save" "moves=manor.smoke.moves")
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 recorded)
    add_test(NAME manor.smoke.again-${name}
             COMMAND manor ${DAI_SMOKE_ARGS} +run.play "${CMAKE_CURRENT_BINARY_DIR}/smoke-runs/${name}.run" +run.play_quit true
             WORKING_DIRECTORY $<TARGET_FILE_DIR:manor>)
    set_tests_properties(${recorded} PROPERTIES FIXTURES_SETUP manor-run-${name})
    set_tests_properties(manor.smoke.again-${name} PROPERTIES
        LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT} FIXTURES_REQUIRED manor-run-${name}
        PASS_REGULAR_EXPRESSION "run.play: played to its end"
        FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
endforeach()
