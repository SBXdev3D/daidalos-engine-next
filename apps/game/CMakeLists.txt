# What every game shares (ADR-0140): the shell of menus, options, loading, saves' keys, photo mode and captions, the
# controls that players rebind, the flashlight's beam, the house's mind (ADR-0194), and what someone who explores a level
# carries and uses (ADR-0202). The factory (apps/sandbox) and the manor (apps/manor) are its rules.
add_library(game STATIC
    include/game/Body.hpp
    include/game/Controls.hpp
    include/game/Credits.hpp
    include/game/Flashlight.hpp
    include/game/House.hpp
    include/game/Interface.hpp
    include/game/Menus.hpp
    include/game/PhotoMode.hpp
    include/game/Playtest.hpp
    include/game/Remarks.hpp
    include/game/Shell.hpp
    include/game/world/Carrier.hpp
    include/game/world/CreakingFloors.hpp
    include/game/world/Files.hpp
    include/game/world/FilesScreen.hpp
    include/game/world/FuseBox.hpp
    include/game/world/Interactables.hpp
    include/game/world/Inventory.hpp
    include/game/world/InventoryScreen.hpp
    include/game/world/Ladders.hpp
    include/game/world/Lifts.hpp
    include/game/world/Map.hpp
    include/game/world/MapScreen.hpp
    include/game/world/Puzzles.hpp
    include/game/world/Saves.hpp
    include/game/world/TagValues.hpp
    include/game/world/TypewriterScreen.hpp
    include/game/world/Use.hpp
    include/game/world/Walker.hpp
    src/Body.cpp
    src/Controls.cpp
    src/Credits.cpp
    src/Flashlight.cpp
    src/House.cpp
    src/Interface.cpp
    src/Menus.cpp
    src/PhotoMode.cpp
    src/Playtest.cpp
    src/Remarks.cpp
    src/Shell.cpp
    src/world/Carrier.cpp
    src/world/CreakingFloors.cpp
    src/world/Files.cpp
    src/world/FilesScreen.cpp
    src/world/FuseBox.cpp
    src/world/Interactables.cpp
    src/world/Inventory.cpp
    src/world/InventoryScreen.cpp
    src/world/HeavyThings.cpp
    src/world/Ladders.cpp
    src/world/Lifts.cpp
    src/world/Map.cpp
    src/world/MapScreen.cpp
    src/world/Puzzles.cpp
    src/world/Saves.cpp
    src/world/TypewriterScreen.cpp
    src/world/Use.cpp
    src/world/Walker.cpp)
target_include_directories(game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(game PUBLIC daidalos::app daidalos::scene)
target_compile_definitions(game PRIVATE DAI_VERSION="${PROJECT_VERSION}")
set_target_properties(game PROPERTIES FOLDER "apps")
dai_configure_target(game)
