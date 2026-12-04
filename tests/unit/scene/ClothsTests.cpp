// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/physics/Cloth.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/resources/ModelData.hpp>
#include <daidalos/scene/Cloths.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <vector>

using namespace daidalos;
using scene::AirBox;
using scene::AirField;
using scene::HungCloth;
using scene::JointMatrices;
using scene::LevelCloth;

namespace {

constexpr float kFrame = 1.0f / 60.0f;

// A cloth of the level hung at a place, as a level makes it: what is drawn of it left out.
ecs::Entity Hang(ecs::World& world, const glm::vec3& position, const LevelCloth& cloth = {}) {
    const ecs::Entity entity = world.Create();
    ecs::LocalTransform transform;
    transform.translation = position;
    world.Add<ecs::LocalTransform>(entity, transform);
    world.Add<JointMatrices>(entity);
    world.Add<HungCloth>(entity, scene::ClothDescOf(cloth));
    return entity;
}

// A box of wind around a place, blowing one way.
ecs::Entity Blow(ecs::World& world, const glm::vec3& position, const glm::vec3& size, const glm::vec3& velocity) {
    const ecs::Entity entity = world.Create();
    ecs::LocalTransform transform;
    transform.translation = position;
    transform.scale = size;
    world.Add<ecs::LocalTransform>(entity, transform);
    world.Add<scene::WindVolume>(entity, scene::WindVolume{.velocity = velocity});
    return entity;
}

// Frames of a sixtieth of a second, for so many seconds; what the last one did.
scene::ClothStats RunFor(ecs::World& world, const physics::PhysicsWorld& physics, float seconds,
                         const scene::ClothEye& eye = {}, const renderer::Atmosphere& atmosphere = {}) {
    scene::ClothStats stats;
    float time = 0.0f;
    do {
        ecs::PropagateTransforms(world);
        stats = scene::StepCloths(world, physics, atmosphere, eye, kFrame, time);
        time += kFrame;
    } while (time < seconds);
    return stats;
}

// The middle of a cloth's bottom edge.
glm::vec3 Hem(const HungCloth& hung) {
    const physics::Cloth& cloth = *hung.cloth;
    return cloth.Points()[cloth.Index(cloth.Desc().columns / 2, cloth.Desc().rows - 1)];
}

} // namespace

TEST(ClothDescOf, ACurtainHasThePointsItsFoldsAndItsHeightAskFor) {
    const physics::ClothDesc desc = scene::ClothDescOf({.size = {1.2f, 3.2f}, .gather = 0.5f, .folds = 4});
    EXPECT_FLOAT_EQ(desc.width, 1.2f);
    EXPECT_FLOAT_EQ(desc.height, 3.2f);
    // Six points a fold and one to close the last; a point every 16 cm down, and one for the hem.
    EXPECT_EQ(desc.columns, 25U);
    EXPECT_EQ(desc.rows, 21U);
    EXPECT_EQ(desc.folds, 4U);
}

TEST(ClothDescOf, AFlatClothHasNoFoldsAndAHugeOneNoMoreThanItsShare) {
    const physics::ClothDesc banner = scene::ClothDescOf({.size = {0.9f, 2.0f}, .gather = 1.0f, .folds = 4});
    EXPECT_EQ(banner.folds, 0U);
    EXPECT_EQ(banner.columns, 11U);
    const physics::ClothDesc huge = scene::ClothDescOf({.size = {30.0f, 30.0f}, .gather = 0.4f, .folds = 50});
    EXPECT_EQ(huge.columns, 40U);
    EXPECT_EQ(huge.rows, 28U);
    EXPECT_LE(huge.folds * 6U, 39U);
    const physics::ClothDesc tiny = scene::ClothDescOf({.size = {0.0f, -1.0f}, .gather = 0.0f, .folds = 0});
    EXPECT_GT(tiny.width, 0.0f);
    EXPECT_GT(tiny.height, 0.0f);
    EXPECT_FLOAT_EQ(tiny.gather, 0.3f);
    EXPECT_GE(tiny.folds, 1U);
    EXPECT_GE(tiny.columns, 3U);
    EXPECT_GE(tiny.rows, 4U);
}

TEST(MakeClothModel, IsTheClothLaidFlatEachVertexOnItsOwnJoint) {
    const LevelCloth cloth{.size = {1.2f, 2.4f}, .gather = 0.5f, .folds = 4, .color = {0.3f, 0.05f, 0.05f}};
    const physics::ClothDesc desc = scene::ClothDescOf(cloth);
    const resources::ModelData model = scene::MakeClothModel(cloth);
    ASSERT_EQ(model.primitives.size(), 1U);
    const resources::MeshData& mesh = model.primitives[0].mesh;
    ASSERT_EQ(mesh.vertices.size(), static_cast<std::size_t>(desc.columns) * desc.rows);
    ASSERT_EQ(mesh.skin.size(), mesh.vertices.size());
    for (std::uint32_t row = 0; row < desc.rows; ++row) {
        for (std::uint32_t column = 0; column < desc.columns; ++column) {
            const std::size_t index = (static_cast<std::size_t>(row) * desc.columns) + column;
            EXPECT_EQ(mesh.vertices[index].position, physics::ClothFlat(desc, column, row));
            EXPECT_EQ(mesh.vertices[index].normal, glm::vec3(0.0f, 0.0f, 1.0f));
            EXPECT_EQ(mesh.skin[index].joints[0], index);
            EXPECT_EQ(mesh.skin[index].weights, glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));
        }
    }
    // Two triangles a square, counter-clockwise seen from its face.
    ASSERT_EQ(mesh.indices.size(), static_cast<std::size_t>(desc.columns - 1) * (desc.rows - 1) * 6);
    for (std::size_t index = 0; index < mesh.indices.size(); index += 3) {
        const glm::vec3 a = mesh.vertices[mesh.indices[index]].position;
        const glm::vec3 b = mesh.vertices[mesh.indices[index + 1]].position;
        const glm::vec3 c = mesh.vertices[mesh.indices[index + 2]].position;
        EXPECT_GT(glm::cross(b - a, c - a).z, 0.0f) << "triangle " << index / 3;
    }
    // Its texture is laid in meters from its lower left corner.
    EXPECT_NEAR(glm::distance(mesh.vertices.back().uv, glm::vec2(1.2f, 0.0f)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::distance(mesh.vertices.front().uv, glm::vec2(0.0f, 2.4f)), 0.0f, 1e-5f);

    // Seen from both sides, in its color; drawn by a skin whose joints are given, not entities.
    ASSERT_EQ(model.materials.size(), 1U);
    EXPECT_TRUE(model.materials[0].doubleSided);
    EXPECT_EQ(glm::vec3(model.materials[0].baseColorFactor), cloth.color);
    EXPECT_TRUE(model.images.empty());
    ASSERT_EQ(model.nodes.size(), 1U);
    EXPECT_NE(model.nodes[0].name, "level"); // No game takes it for a wall.
    ASSERT_TRUE(model.nodes[0].skin.has_value());
    ASSERT_EQ(model.skins.size(), 1U);
    EXPECT_TRUE(model.skins[0].joints.empty());
}

TEST(MakeClothModel, ASetOfTexturesIsReadFromTheLevelsDirectoryAndTiled) {
    const LevelCloth cloth{.size = {1.0f, 2.0f}, .material = "Kit/Materials/velvet", .tile = 0.25f};
    const resources::ModelData model = scene::MakeClothModel(cloth, "assets/Manor");
    ASSERT_EQ(model.images.size(), 3U);
    EXPECT_EQ(model.images[0].file, std::filesystem::path("assets/Manor/Kit/Materials/velvet_d.ktx2"));
    EXPECT_EQ(model.images[1].file, std::filesystem::path("assets/Manor/Kit/Materials/velvet_n.ktx2"));
    EXPECT_EQ(model.images[2].file, std::filesystem::path("assets/Manor/Kit/Materials/velvet_mr.ktx2"));
    EXPECT_TRUE(model.materials[0].baseColorImage.has_value());
    // Four repeats a meter.
    EXPECT_NEAR(model.primitives[0].mesh.vertices.front().uv.y, 8.0f, 1e-4f);
}

TEST(ClothKey, ClothsOfOneSizeAndLookShareAModel) {
    const LevelCloth velvet{.size = {1.2f, 3.0f}, .color = {0.3f, 0.05f, 0.05f}, .material = "Kit/Materials/velvet"};
    LevelCloth same = velvet;
    // How heavy it is does not change what is drawn.
    same.weight = 0.9f;
    same.limp = 0.1f;
    EXPECT_EQ(scene::ClothKey(velvet), scene::ClothKey(same));
    LevelCloth other = velvet;
    other.color.g = 0.3f;
    EXPECT_NE(scene::ClothKey(velvet), scene::ClothKey(other));
    other = velvet;
    other.size.y = 2.0f;
    EXPECT_NE(scene::ClothKey(velvet), scene::ClothKey(other));
    other = velvet;
    other.folds = 2;
    EXPECT_NE(scene::ClothKey(velvet), scene::ClothKey(other));
}

TEST(AirVelocity, TheLevelsWindGustsAsTheParticlesDoes) {
    const AirField still;
    EXPECT_EQ(scene::AirVelocity(still, {3.0f, 1.0f, -2.0f}, 4.0f), glm::vec3(0.0f));
    const AirField steady{.wind = {2.0f, 0.0f, 1.0f}};
    EXPECT_EQ(scene::AirVelocity(steady, {3.0f, 1.0f, -2.0f}, 4.0f), glm::vec3(2.0f, 0.0f, 1.0f));

    // ParticleSimulate.slang's Gust, by hand.
    const AirField gusty{.wind = {2.0f, 0.0f, 1.0f}, .gust = 0.5f, .gustFrequency = 0.2f};
    const glm::vec3 place(3.0f, 1.0f, -2.0f);
    const float time = 4.3f;
    const float phase = (6.2831853f * 0.2f * time) - (glm::dot(place, gusty.wind) * 0.05f);
    const float strength = 1.0f + (0.5f * ((0.6f * std::sin(phase)) + (0.4f * std::sin((phase * 2.37f) + 1.3f))));
    EXPECT_NEAR(glm::distance(scene::AirVelocity(gusty, place, time), gusty.wind * strength), 0.0f, 1e-5f);
    // It is never blown backward by its own gusts.
    const AirField wild{.wind = {1.0f, 0.0f, 0.0f}, .gust = 5.0f, .gustFrequency = 1.0f};
    for (int step = 0; step < 100; ++step) {
        EXPECT_GE(scene::AirVelocity(wild, place, static_cast<float>(step) * 0.037f).x, 0.0f);
    }
}

TEST(AirVelocity, ABoxOfWindBlowsInsideItAndFadesAtItsFaces) {
    ecs::World world;
    Blow(world, {10.0f, 1.0f, 0.0f}, {4.0f, 2.0f, 2.0f}, {0.0f, 0.0f, 3.0f});
    ecs::PropagateTransforms(world);
    const AirField air = scene::AirOf(world, {});
    ASSERT_EQ(air.boxes.size(), 1U);
    // At its heart, all of it; outside, none; a tenth of the way in from a face, a third of it (its edge is 0.3).
    EXPECT_NEAR(glm::distance(scene::AirVelocity(air, {10.0f, 1.0f, 0.0f}, 0.0f), glm::vec3(0.0f, 0.0f, 3.0f)), 0.0f,
                1e-5f);
    EXPECT_EQ(scene::AirVelocity(air, {12.5f, 1.0f, 0.0f}, 0.0f), glm::vec3(0.0f));
    EXPECT_EQ(scene::AirVelocity(air, {10.0f, 2.5f, 0.0f}, 0.0f), glm::vec3(0.0f));
    EXPECT_NEAR(scene::AirVelocity(air, {11.8f, 1.0f, 0.0f}, 0.0f).z, 1.0f, 1e-4f);
    // The sphere around it holds all of it.
    EXPECT_NEAR(glm::distance(air.boxes[0].center, glm::vec3(10.0f, 1.0f, 0.0f)), 0.0f, 1e-5f);
    EXPECT_GE(air.boxes[0].radius, glm::length(glm::vec3(2.0f, 1.0f, 1.0f)) - 1e-4f);
}

TEST(AirVelocity, ABoxsWindTurnsWithItAndIsNotStretchedByItsSize) {
    ecs::World world;
    const ecs::Entity box = Blow(world, {0.0f, 0.0f, 0.0f}, {6.0f, 6.0f, 6.0f}, {0.0f, 0.0f, 2.0f});
    // Turned a quarter about +Y: its +Z is the world's +X.
    world.Get<ecs::LocalTransform>(box).rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    Blow(world, {50.0f, 0.0f, 0.0f}, {2.0f, 2.0f, 2.0f}, {9.0f, 0.0f, 0.0f});
    world.Add<scene::WindVolume>(world.Create(), scene::WindVolume{.velocity = {7.0f, 0.0f, 0.0f}}); // Nowhere.
    ecs::Entity off = Blow(world, {0.0f, 0.0f, 0.0f}, {6.0f, 6.0f, 6.0f}, {0.0f, 5.0f, 0.0f});
    world.Get<scene::WindVolume>(off).enabled = false;
    ecs::PropagateTransforms(world);
    const AirField air = scene::AirOf(world, {.wind = {0.0f, 0.0f, -0.5f}});
    EXPECT_EQ(air.boxes.size(), 2U);
    // The level's wind and the box's, added.
    EXPECT_NEAR(glm::distance(scene::AirVelocity(air, glm::vec3(0.0f), 0.0f), glm::vec3(2.0f, 0.0f, -0.5f)), 0.0f,
                1e-4f);
}

TEST(WithEddies, StillAirIsStillAndAWindIsUnevenFromPlaceToPlace) {
    EXPECT_EQ(scene::WithEddies(glm::vec3(0.0f), {1.0f, 2.0f, 3.0f}, 5.0f), glm::vec3(0.0f));
    const glm::vec3 wind(0.0f, 0.0f, 2.0f);
    glm::vec3 sum(0.0f);
    float least = 1e9f;
    float most = 0.0f;
    int count = 0;
    for (int across = 0; across < 20; ++across) {
        for (int down = 0; down < 20; ++down) {
            const glm::vec3 place(static_cast<float>(across) * 0.11f, static_cast<float>(down) * -0.13f, 0.3f);
            const glm::vec3 air = scene::WithEddies(wind, place, 1.7f);
            sum += air;
            least = std::min(least, air.z);
            most = std::max(most, air.z);
            ++count;
            // No eddy is stronger than the wind that carries it.
            EXPECT_LT(glm::distance(air, wind), 2.0f);
        }
    }
    // Uneven across a curtain, and the wind it was on the whole.
    EXPECT_GT(most - least, 0.6f);
    EXPECT_NEAR(glm::distance(sum / static_cast<float>(count), wind), 0.0f, 0.6f);
    // And from one moment to the next.
    EXPECT_GT(glm::distance(scene::WithEddies(wind, {0.4f, -1.0f, 0.0f}, 1.0f),
                            scene::WithEddies(wind, {0.4f, -1.0f, 0.0f}, 1.4f)),
              0.05f);
}

TEST(StepCloths, AClothIsHungAndGivenItsJointsTheFirstTimeEvenInAFrameOfNoTime) {
    ecs::World world;
    const physics::PhysicsWorld physics;
    const LevelCloth level{.size = {1.2f, 2.4f}, .gather = 0.5f, .folds = 4};
    const ecs::Entity entity = Hang(world, {5.0f, 3.0f, -2.0f}, level);
    ecs::PropagateTransforms(world);
    const scene::ClothStats stats = scene::StepCloths(world, physics, {}, {}, 0.0f, 0.0f);
    EXPECT_EQ(stats.cloths, 1U);
    EXPECT_EQ(stats.stepped, 0U);

    const HungCloth& hung = world.Get<HungCloth>(entity);
    ASSERT_TRUE(hung.cloth.has_value());
    const physics::Cloth& cloth = *hung.cloth;
    const JointMatrices& joints = world.Get<JointMatrices>(entity);
    ASSERT_EQ(joints.now.size(), cloth.Points().size());
    EXPECT_TRUE(joints.before.empty());
    // Each joint takes its vertex of the cloth laid flat to where its point is, and turns it as the cloth is there.
    for (std::uint32_t row = 0; row < cloth.Desc().rows; row += 4) {
        for (std::uint32_t column = 0; column < cloth.Desc().columns; column += 3) {
            const std::size_t index = cloth.Index(column, row);
            const glm::vec3 flat = physics::ClothFlat(cloth.Desc(), column, row);
            EXPECT_NEAR(glm::distance(glm::vec3(joints.now[index] * glm::vec4(flat, 1.0f)), cloth.Points()[index]),
                        0.0f, 1e-4f);
            EXPECT_NEAR(glm::distance(glm::vec3(joints.now[index] * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)),
                                      cloth.Frame(column, row)[2]),
                        0.0f, 1e-5f);
        }
    }
    // It hangs under its entity, over half its width (to a centimeter or two: its folds are found by halving), and
    // has settled.
    EXPECT_NEAR(cloth.Points()[0].x, 5.0f - 0.3f, 1e-3f);
    EXPECT_NEAR(cloth.Points()[cloth.Desc().columns - 1].x, 5.0f + 0.3f, 0.02f);
    EXPECT_NEAR(Hem(hung).y, 3.0f - 2.4f, 0.05f);
    EXPECT_LT(cloth.Speed(), 0.3f);
}

TEST(StepCloths, ABoxOfWindBlowsAClothAndItsJointsRememberWhereTheyWere) {
    ecs::World world;
    const physics::PhysicsWorld physics;
    const ecs::Entity entity = Hang(world, {0.0f, 3.0f, 0.0f}, {.size = {1.2f, 2.4f}, .gather = 0.5f, .weight = 0.2f});
    Blow(world, {0.0f, 2.0f, 0.0f}, {6.0f, 8.0f, 6.0f}, {0.0f, 0.0f, 2.0f});
    const scene::ClothStats stats = RunFor(world, physics, 3.0f);
    EXPECT_EQ(stats.stepped, 1U);
    EXPECT_EQ(stats.asleep, 0U);
    const HungCloth& hung = world.Get<HungCloth>(entity);
    EXPECT_GT(Hem(hung).z, 0.15f);
    // Where the last view drew it, for motion vectors: not where it is now, but a frame's motion from it.
    const JointMatrices& joints = world.Get<JointMatrices>(entity);
    const physics::ClothDesc& desc = hung.cloth->Desc();
    ASSERT_EQ(joints.before.size(), joints.now.size());
    float moved = 0.0f;
    for (std::uint32_t row = 0; row < desc.rows; ++row) {
        for (std::uint32_t column = 0; column < desc.columns; ++column) {
            const std::size_t index = hung.cloth->Index(column, row);
            const glm::vec4 flat(physics::ClothFlat(desc, column, row), 1.0f);
            moved = std::max(
                moved, glm::distance(glm::vec3(joints.now[index] * flat), glm::vec3(joints.before[index] * flat)));
        }
    }
    EXPECT_GT(moved, 1e-5f);
    EXPECT_LT(moved, 0.1f);
    // A frame of no time, as in a pause: it hangs as it was, and did not move.
    const glm::vec3 hem = Hem(hung);
    EXPECT_EQ(scene::StepCloths(world, physics, {}, {}, 0.0f, 3.0f).stepped, 0U);
    EXPECT_EQ(Hem(hung), hem);
    EXPECT_TRUE(world.Get<JointMatrices>(entity).before.empty());
}

TEST(StepCloths, TheLevelsWindBlowsEveryCloth) {
    ecs::World world;
    const physics::PhysicsWorld physics;
    const ecs::Entity entity = Hang(world, {0.0f, 3.0f, 0.0f}, {.size = {1.2f, 2.4f}, .gather = 1.0f, .weight = 0.2f});
    RunFor(world, physics, 3.0f, {}, {.wind = {0.0f, 0.0f, -2.0f}});
    EXPECT_LT(Hem(world.Get<HungCloth>(entity)).z, -0.15f);
}

TEST(StepCloths, InStillAirAClothIsLeftToHangUntilSomeoneWalksIntoIt) {
    ecs::World world;
    physics::PhysicsWorld physics;
    const ecs::Entity entity = Hang(world, {0.0f, 2.4f, 0.0f}, {.size = {1.2f, 2.2f}, .gather = 1.0f});
    scene::ClothStats stats = RunFor(world, physics, 8.0f);
    EXPECT_EQ(stats.stepped, 0U);
    EXPECT_EQ(stats.asleep, 1U);
    EXPECT_TRUE(world.Get<JointMatrices>(entity).before.empty());
    const glm::vec3 hem = Hem(world.Get<HungCloth>(entity));
    EXPECT_NEAR(hem.z, 0.0f, 0.02f);

    // Someone stands in it: it gives way, and stays out of them.
    const physics::CharacterHandle character =
        physics.AddCharacter({.radius = 0.35f, .height = 1.8f}, {0.0f, 0.0f, 0.15f});
    stats = RunFor(world, physics, 2.0f);
    EXPECT_EQ(stats.stepped, 1U);
    const physics::Cloth& cloth = *world.Get<HungCloth>(entity).cloth;
    for (const glm::vec3& point : cloth.Points()) {
        if (point.y > 0.4f && point.y < 1.4f) {
            EXPECT_GT(glm::distance(glm::vec2(point.x, point.z), glm::vec2(0.0f, 0.15f)), 0.35f);
        }
    }
    EXPECT_LT(Hem(world.Get<HungCloth>(entity)).z, -0.15f);
    // They leave: it falls back, and is left to hang again.
    physics.RemoveCharacter(character);
    stats = RunFor(world, physics, 12.0f);
    EXPECT_EQ(stats.asleep, 1U);
    EXPECT_NEAR(Hem(world.Get<HungCloth>(entity)).z, 0.0f, 0.05f);
}

TEST(StepCloths, OnlyClothsNearTheEyeAndNotFarBehindItMove) {
    ecs::World world;
    const physics::PhysicsWorld physics;
    const LevelCloth light{.size = {1.0f, 2.0f}, .gather = 1.0f, .weight = 0.2f};
    const ecs::Entity ahead = Hang(world, {0.0f, 3.0f, -10.0f}, light);
    const ecs::Entity behind = Hang(world, {0.0f, 3.0f, 10.0f}, light);
    const ecs::Entity close = Hang(world, {0.0f, 3.0f, 3.0f}, light);
    const ecs::Entity far = Hang(world, {0.0f, 3.0f, -40.0f}, light);
    const renderer::Atmosphere windy{.wind = {2.0f, 0.0f, 0.0f}};
    // Looking along -Z from the origin.
    const scene::ClothStats stats =
        RunFor(world, physics, 2.0f, {.position = {0.0f, 1.7f, 0.0f}, .forward = {0.0f, 0.0f, -1.0f}}, windy);
    EXPECT_EQ(stats.cloths, 4U);
    EXPECT_EQ(stats.stepped, 2U);
    EXPECT_GT(Hem(world.Get<HungCloth>(ahead)).x, 0.1f);
    EXPECT_GT(Hem(world.Get<HungCloth>(close)).x, 0.1f); // Behind, but near: a turn of the head shows it.
    // The others hang where their hem's point hangs in still air.
    const physics::ClothDesc& desc = world.Get<HungCloth>(behind).cloth->Desc();
    const float still = physics::ClothFlat(desc, desc.columns / 2, desc.rows - 1).x;
    EXPECT_NEAR(Hem(world.Get<HungCloth>(behind)).x, still, 0.01f);
    EXPECT_NEAR(Hem(world.Get<HungCloth>(far)).x, still, 0.01f);
    // With no way it looks, the eye sees all round.
    EXPECT_EQ(RunFor(world, physics, 0.1f, {.position = {0.0f, 1.7f, 0.0f}}, windy).stepped, 3U);
}

TEST(StepCloths, MoreClothsThanAFrameMovesTakeTurns) {
    ecs::World world;
    const physics::PhysicsWorld physics;
    // Eight curtains of 700 points round the eye: a frame moves 1600 points, two of them.
    const LevelCloth tall{.size = {1.3f, 6.3f}, .gather = 0.5f, .folds = 4, .weight = 0.3f};
    std::vector<ecs::Entity> cloths;
    for (int index = 0; index < 8; ++index) {
        cloths.push_back(Hang(world, {static_cast<float>(index) * 1.5f, 6.5f, -4.0f}, tall));
    }
    const renderer::Atmosphere windy{.wind = {0.0f, 0.0f, 1.5f}};
    const scene::ClothEye eye{.position = {5.0f, 1.7f, 0.0f}};
    std::vector<int> moved(cloths.size(), 0);
    for (int frame = 0; frame < 8; ++frame) {
        ecs::PropagateTransforms(world);
        const scene::ClothStats stats =
            scene::StepCloths(world, physics, windy, eye, kFrame, static_cast<float>(frame) * kFrame);
        EXPECT_GE(stats.stepped, 1U);
        EXPECT_LE(stats.points, 1600U);
        for (std::size_t index = 0; index < cloths.size(); ++index) {
            moved[index] += world.Get<JointMatrices>(cloths[index]).before.empty() ? 0 : 1;
        }
    }
    // Every one of them moved, the farthest as often as the nearest, give or take a frame.
    const auto [least, most] = std::ranges::minmax(moved);
    EXPECT_GE(least, 2);
    EXPECT_LE(most - least, 1);
}

TEST(StepCloths, ARoomOfCurtainsInADraughtIsMovedWithinTheFramesPoints) {
    // The manor's drapes (dress_cloth.py): two to a window, four windows, a gusting draught through each.
    ecs::World world;
    const physics::PhysicsWorld physics;
    const LevelCloth velvet{.size = {1.6f, 3.0f}, .gather = 0.5f, .folds = 4, .weight = 0.36f, .limp = 0.55f};
    for (int window = 0; window < 4; ++window) {
        const float x = static_cast<float>(window) * 3.0f;
        Hang(world, {x - 0.45f, 3.1f, -5.0f}, velvet);
        Hang(world, {x + 0.45f, 3.1f, -5.0f}, velvet);
        const ecs::Entity draught = Blow(world, {x, 1.6f, -4.5f}, {2.4f, 3.4f, 1.6f}, {0.0f, 0.0f, 0.75f});
        world.Get<scene::WindVolume>(draught).gust = 1.0f;
    }
    const scene::ClothEye eye{.position = {4.5f, 1.7f, 0.0f}, .forward = {0.0f, 0.0f, -1.0f}};
    RunFor(world, physics, 1.0f, eye);
    const auto start = std::chrono::steady_clock::now();
    std::size_t points = 0;
    constexpr int kFrames = 300;
    for (int frame = 0; frame < kFrames; ++frame) {
        ecs::PropagateTransforms(world);
        const scene::ClothStats stats =
            scene::StepCloths(world, physics, {}, eye, kFrame, 1.0f + (static_cast<float>(frame) * kFrame));
        EXPECT_LE(stats.points, 1600U);
        EXPECT_EQ(stats.asleep, 0U);
        points += stats.points;
    }
    const double milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / kFrames;
    std::printf("Eight curtains in a draught: %.3f ms a frame, %zu points a frame\n", milliseconds,
                points / static_cast<std::size_t>(kFrames));
}

TEST(StepCloths, AClothStaysOverTheFloorAndBeforeTheWallOfItsLevel) {
    ecs::World world;
    physics::PhysicsWorld physics;
    // A floor at y = 0 and a wall at z = -0.2, facing +Z.
    const std::array<glm::vec3, 8> positions{glm::vec3(-5.0f, 0.0f, -5.0f), glm::vec3(-5.0f, 0.0f, 5.0f),
                                             glm::vec3(5.0f, 0.0f, 5.0f),   glm::vec3(5.0f, 0.0f, -5.0f),
                                             glm::vec3(-5.0f, 0.0f, -0.2f), glm::vec3(5.0f, 0.0f, -0.2f),
                                             glm::vec3(5.0f, 5.0f, -0.2f),  glm::vec3(-5.0f, 5.0f, -0.2f)};
    const std::array<std::uint32_t, 12> indices{0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    ASSERT_TRUE(physics.AddStaticMesh(positions, indices).has_value());
    // A curtain longer than its pole is high, in a wind that blows it at the wall.
    const ecs::Entity entity = Hang(world, {0.0f, 2.0f, 0.0f}, {.size = {1.2f, 2.3f}, .gather = 1.0f, .weight = 0.15f});
    Blow(world, {0.0f, 1.0f, 0.0f}, {6.0f, 8.0f, 6.0f}, {0.0f, 0.0f, -3.0f});
    RunFor(world, physics, 3.0f);
    const HungCloth& hung = world.Get<HungCloth>(entity);
    EXPECT_TRUE(hung.placed);
    EXPECT_EQ(hung.planes.size(), 2U);
    for (const glm::vec3& point : hung.cloth->Points()) {
        EXPECT_GT(point.y, 0.0f);
        EXPECT_GT(point.z, -0.2f);
    }
}

TEST(StepCloths, AnEntitysScaleDoesNotSizeItsClothAndItsTurnTurnsIt) {
    ecs::World world;
    const physics::PhysicsWorld physics;
    const ecs::Entity entity = Hang(world, {0.0f, 3.0f, 0.0f}, {.size = {1.0f, 2.0f}, .gather = 1.0f});
    ecs::LocalTransform& transform = world.Get<ecs::LocalTransform>(entity);
    transform.scale = glm::vec3(3.0f, 0.5f, 7.0f);
    // A quarter turn about +Y: its top edge lies along the world's -Z.
    transform.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    RunFor(world, physics, 0.5f);
    const physics::Cloth& cloth = *world.Get<HungCloth>(entity).cloth;
    const glm::vec3 first = cloth.Points()[0];
    const glm::vec3 last = cloth.Points()[cloth.Desc().columns - 1];
    EXPECT_NEAR(glm::distance(first, glm::vec3(0.0f, 3.0f, 0.5f)), 0.0f, 1e-3f);
    EXPECT_NEAR(glm::distance(last, glm::vec3(0.0f, 3.0f, -0.5f)), 0.0f, 1e-3f);
    EXPECT_NEAR(Hem(world.Get<HungCloth>(entity)).y, 1.0f, 0.05f);
}
