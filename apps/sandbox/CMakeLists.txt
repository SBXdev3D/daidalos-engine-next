# The game, as a library: the sandbox runs it, and the editor plays levels with it in its own window (ADR-0110).
add_library(sandbox_game STATIC
    src/AimAssist.cpp
    src/AimAssist.hpp
    src/Balance.cpp
    src/Balance.hpp
    src/Bot.cpp
    src/Bot.hpp
    src/Breeds.cpp
    src/Breeds.hpp
    src/Combat.cpp
    src/Combat.hpp
    src/Controls.cpp
    src/Controls.hpp
    src/Factory.cpp
    src/Factory.hpp
    src/Game.cpp
    src/Grab.cpp
    src/Game.hpp
    src/HerBody.cpp
    src/HerBody.hpp
    src/HouseEvents.cpp
    src/HouseEvents.hpp
    src/Hud.cpp
    src/Hud.hpp
    src/Wounds.cpp
    src/Wounds.hpp)
target_include_directories(sandbox_game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(sandbox_game PUBLIC game)
target_compile_definitions(sandbox_game PRIVATE DAI_VERSION="${PROJECT_VERSION}")
set_target_properties(sandbox_game PROPERTIES FOLDER "apps")
dai_configure_target(sandbox_game)

dai_add_app(NAME sandbox PRODUCT factory
    SOURCES
        src/Main.cpp
    DEPS
        sandbox_game
    CONFIG
        sandbox.cfg)

# Every scene the sandbox supports, played for a few seconds with the validation layers on (ADR-0074): the
# same scenes run on Windows and Linux. A logged error or a crash fails the test. They take the GPU and a
# window, so they run one at a time; `ctest -LE smoke` leaves them out.
set(dai_smoke_scenes
    "factory=Factory/Factory.level.json"
    "effects-room=Factory/EffectsRoom.level.json"
    "starter=Starter/Starter.level.json"
    "cornell=cornell"
    "mirrors=mirrors"
    "corridor=corridor")
foreach(entry IN LISTS dai_smoke_scenes)
    string(REPLACE "=" ";" pair "${entry}")
    list(GET pair 0 name)
    list(GET pair 1 scene)
    add_test(NAME sandbox.smoke.${name}
             COMMAND sandbox ${DAI_SMOKE_ARGS} +renderer.validation true +sandbox.menu false +sandbox.frames 150
                     +sandbox.scene "${scene}"
             WORKING_DIRECTORY $<TARGET_FILE_DIR:sandbox>)
    set_tests_properties(sandbox.smoke.${name} PROPERTIES
        LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
        FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
endforeach()
add_test(NAME sandbox.smoke.showcase
         COMMAND sandbox ${DAI_SMOKE_ARGS} +renderer.validation true +sandbox.menu false +sandbox.frames 150 +sandbox.showcase true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:sandbox>)
set_tests_properties(sandbox.smoke.showcase PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# A lift called and ridden from the ground floor to the second (ADR-0219), where the player steps out.
add_test(NAME sandbox.smoke.lift
         COMMAND sandbox ${DAI_SMOKE_ARGS} +renderer.validation true +sandbox.menu false +sandbox.scene "Factory/LiftGallery.level.json"
                 +sandbox.start "0.1 1.6 2.7 -12 -8" +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/lift.input" +input.script_quit true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:sandbox>)
set_tests_properties(sandbox.smoke.lift PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT}
    PASS_REGULAR_EXPRESSION "Player's feet at [^ ]+ 6[.]40 [2-7]"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|Validation Error")
# The factory's run played again (ADR-0205): its zombies come for the player.
add_test(NAME sandbox.smoke.record
         COMMAND sandbox ${DAI_SMOKE_ARGS} +sandbox.menu false +input.script "${CMAKE_CURRENT_SOURCE_DIR}/smoke/shots.input"
                 +input.script_quit true +run.record "${CMAKE_CURRENT_BINARY_DIR}/smoke-runs/factory.run"
         WORKING_DIRECTORY $<TARGET_FILE_DIR:sandbox>)
set_tests_properties(sandbox.smoke.record PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT} FIXTURES_SETUP sandbox-run
    PASS_REGULAR_EXPRESSION "input.script: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]|run.record: .*written")
add_test(NAME sandbox.smoke.again
         COMMAND sandbox ${DAI_SMOKE_ARGS} +run.play "${CMAKE_CURRENT_BINARY_DIR}/smoke-runs/factory.run" +run.play_quit true
         WORKING_DIRECTORY $<TARGET_FILE_DIR:sandbox>)
set_tests_properties(sandbox.smoke.again PROPERTIES
    LABELS smoke RUN_SERIAL TRUE TIMEOUT ${DAI_SMOKE_TIMEOUT} FIXTURES_REQUIRED sandbox-run
    PASS_REGULAR_EXPRESSION "run.play: played to its end"
    FAIL_REGULAR_EXPRESSION "[[]error[]]|[[]critical[]]")
