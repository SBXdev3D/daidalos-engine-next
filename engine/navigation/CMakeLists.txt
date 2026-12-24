dai_add_module(NAME navigation
    SOURCES
        include/daidalos/navigation/Crowd.hpp
        include/daidalos/navigation/NavMesh.hpp
        src/Crowd.cpp
        src/NavMesh.cpp
        src/NavMeshImpl.hpp
    PUBLIC_DEPS
        daidalos::core
        glm::glm
    PRIVATE_DEPS
        RecastNavigation::Recast
        RecastNavigation::Detour
        RecastNavigation::DetourCrowd)
