// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/Cloth.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/resources/ModelData.hpp>
#include <daidalos/scene/Level.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace daidalos::scene {

/// ECS component: a cloth hung from the entity (ADR-0186): a curtain, a banner, a sheet on a line. Its top edge
/// lies along the entity's X with its middle at the entity, it hangs down the entity's -Y and its face looks along
/// the entity's +Z; the entity's scale does not size it. StepCloths moves it, and gives the entity's
/// SkinnedMeshRenderer its joints as JointMatrices.
struct HungCloth {
    physics::ClothDesc desc;
    /// Made, and left to settle, the first time the cloths are stepped.
    std::optional<physics::Cloth> cloth;
    /// What of the level stands around it, found once: the wall behind it, the floor under it.
    std::vector<physics::ClothPlane> planes;
    bool placed = false;
    /// Where it hung from when it was last looked at, and the seconds it has hung still in still air: after one,
    /// it is left to hang until something moves it.
    glm::mat4 rail{1.0f};
    float still = 0.0f;
    /// The seconds of the frames that left it out, when there were more cloths near than a frame moves, as much of
    /// them as its next step makes up for; and how many frames left it out, which puts it before those that waited
    /// less (ADR-0187).
    float owed = 0.0f;
    int waited = 0;
};

/// The simulation a level's cloth is given: as many points as its size and its folds ask for.
[[nodiscard]] physics::ClothDesc ClothDescOf(const LevelCloth& cloth);
/// The model of a level's cloth (ADR-0186): the cloth laid flat in its entity's frame, one vertex and one joint
/// for each point of its simulation, in one material that is seen from both sides. Texture coordinates are meters,
/// one repeat a tile.
/// materials: the directory LevelCloth::material is relative to, the level's.
[[nodiscard]] resources::ModelData MakeClothModel(const LevelCloth& cloth, const std::filesystem::path& materials = {});
/// The key cloths of the same size, folds and look share their model under.
[[nodiscard]] std::string ClothKey(const LevelCloth& cloth);

/// A box of wind, as WindVolume makes one: the cube from -0.5 to 0.5 once a point is taken into it.
struct AirBox {
    glm::mat4 toBox{1.0f};
    /// Meters a second, in the world.
    glm::vec3 velocity{0.0f};
    float gust = 0.0f;
    float gustFrequency = 0.2f;
    float edge = 0.3f;
    /// The sphere around it, in the world: what is outside it is not in the box.
    glm::vec3 center{0.0f};
    float radius = 0.0f;
};

/// The wind of a scene, for what the CPU moves by it: the level's wind and its boxes of wind. The particles' own
/// is the same wind, read by the GPU (ADR-0053).
struct AirField {
    glm::vec3 wind{0.0f};
    float gust = 0.0f;
    float gustFrequency = 0.2f;
    std::vector<AirBox> boxes;
};

[[nodiscard]] AirField AirOf(ecs::World& world, const renderer::Atmosphere& atmosphere);
/// The air's velocity at a point, in meters a second: what ParticleSimulate.slang's AirVelocity gives the
/// particles there, gusts and all.
[[nodiscard]] glm::vec3 AirVelocity(const AirField& air, const glm::vec3& position, float time);
/// That wind with the eddies no wind is without: a hand to an arm wide, going with it, a share of its speed. An
/// even wind swings a cloth like a board; eddies are what ripples it.
[[nodiscard]] glm::vec3 WithEddies(const glm::vec3& air, const glm::vec3& position, float time);

/// Where the cloths are seen from: those nearest are the ones moved.
struct ClothEye {
    glm::vec3 position{0.0f};
    /// The way it looks, of length 1, or zero when that is not known.
    glm::vec3 forward{0.0f};
};

/// What StepCloths did, for the tests and the profiler.
struct ClothStats {
    std::size_t cloths = 0;
    /// Those it moved, the points they have between them, and those near enough that hang still and were left to.
    std::size_t stepped = 0;
    std::size_t points = 0;
    std::size_t asleep = 0;
};

/// Moves the scene's cloths over a frame (ADR-0186): those nearest the eye, a few at most, by their weight, the
/// wind where they hang, the characters that walk into them and the level around them. The others hang as they
/// were, and so do all of them over a frame of no time. Run it once the world transforms are known, before
/// ExtractScene.
ClothStats StepCloths(ecs::World& world, const physics::PhysicsWorld& physics, const renderer::Atmosphere& atmosphere,
                      const ClothEye& eye, float seconds, float time);

} // namespace daidalos::scene
