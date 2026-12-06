# What every game shares (ADR-0140): the shell of menus, options, loading, saves' keys, photo mode and captions, the
# controls that players rebind, the flashlight's beam, and the house's mind (ADR-0194). The factory (apps/sandbox) and the manor (apps/manor) are
# its rules.
add_library(game STATIC
    include/game/Controls.hpp
    include/game/Credits.hpp
    include/game/Flashlight.hpp
    include/game/House.hpp
    include/game/Interface.hpp
    include/game/Menus.hpp
    include/game/PhotoMode.hpp
    include/game/Shell.hpp
    src/Controls.cpp
    src/Credits.cpp
    src/Flashlight.cpp
    src/House.cpp
    src/Interface.cpp
    src/Menus.cpp
    src/PhotoMode.cpp
    src/Shell.cpp)
target_include_directories(game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(game PUBLIC daidalos::app daidalos::scene)
target_compile_definitions(game PRIVATE DAI_VERSION="${PROJECT_VERSION}")
set_target_properties(game PROPERTIES FOLDER "apps")
dai_configure_target(game)
