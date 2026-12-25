// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Perception.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;

namespace {

ecs::Entity AddLight(ecs::World& world, const scene::Light& light, const glm::vec3& position,
                     const glm::vec3& pointing = {0.0f, -1.0f, 0.0f}) {
    const ecs::Entity entity = world.Create();
    ecs::LocalTransform& transform = world.Add<ecs::LocalTransform>(entity);
    transform.translation = position;
    // The light points down its -Z.
    transform.rotation = glm::quatLookAtRH(pointing, glm::vec3(0.0f, 0.0f, 1.0f));
    world.Add<scene::Light>(entity, light);
    return entity;
}

void AddBox(std::vector<glm::vec3>& positions, std::vector<std::uint32_t>& indices, glm::vec3 low, glm::vec3 high) {
    const auto first = static_cast<std::uint32_t>(positions.size());
    for (int corner = 0; corner < 8; ++corner) {
        positions.emplace_back((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                               (corner & 4) != 0 ? high.z : low.z);
    }
    const std::uint32_t faces[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
                                       {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    for (const auto& face : faces) {
        indices.insert(indices.end(), {first + face[0], first + face[1], first + face[2], first + face[0],
                                       first + face[2], first + face[3]});
    }
}

} // namespace

TEST(PerceptionTest, APointLightFallsOffWithTheSquareOfTheDistance) {
    ecs::World world;
    AddLight(world, {.intensity = 100.0f, .range = 100.0f}, {0.0f, 2.0f, 0.0f});
    ecs::PropagateTransforms(world);
    // 100 candela 2 m away: 25 lux, all but the window's last bit.
    EXPECT_NEAR(scene::Illuminance(world, nullptr, glm::vec3(0.0f)), 25.0f, 0.1f);
    EXPECT_NEAR(scene::Illuminance(world, nullptr, {0.0f, -2.0f, 0.0f}), 100.0f / 16.0f, 0.1f);
}

TEST(PerceptionTest, ASpotLightsOnlyItsCone) {
    ecs::World world;
    AddLight(world, {.type = renderer::LightType::Spot, .intensity = 100.0f, .range = 100.0f}, {0.0f, 2.0f, 0.0f});
    ecs::PropagateTransforms(world);
    EXPECT_GT(scene::Illuminance(world, nullptr, glm::vec3(0.0f)), 20.0f);
    EXPECT_EQ(scene::Illuminance(world, nullptr, {5.0f, 0.0f, 0.0f}), 0.0f);
}

TEST(PerceptionTest, ADimmedOrSkippedLightGivesLess) {
    ecs::World world;
    const ecs::Entity lamp = AddLight(world, {.intensity = 100.0f, .range = 100.0f}, {0.0f, 2.0f, 0.0f});
    ecs::PropagateTransforms(world);
    world.Add<scene::LightState>(lamp).factor = 0.5f;
    EXPECT_NEAR(scene::Illuminance(world, nullptr, glm::vec3(0.0f)), 12.5f, 0.1f);
    EXPECT_EQ(scene::Illuminance(world, nullptr, glm::vec3(0.0f), lamp), 0.0f);
}

TEST(PerceptionTest, ALitCharacterIsLitFromInsideItsOwnBody) {
    // A point at a character's chest is inside its capsule: its own body must not shadow every lamp (ADR-0149).
    ecs::World world;
    physics::PhysicsWorld physics;
    AddLight(world, {.intensity = 100.0f, .range = 100.0f}, {0.0f, 3.0f, 0.0f});
    ecs::PropagateTransforms(world);
    const physics::CharacterHandle character = physics.AddCharacter({}, glm::vec3(0.0f));
    const glm::vec3 chest{0.0f, 1.0f, 0.0f};
    EXPECT_EQ(scene::Illuminance(world, &physics, chest), 0.0f);
    EXPECT_NEAR(scene::Illuminance(world, &physics, chest, {}, physics.CharacterBody(character)), 25.0f, 0.1f);
}

TEST(PerceptionTest, ExposureRisesWithLight) {
    EXPECT_EQ(scene::Exposure(0.0f), 0.0f);
    EXPECT_LT(scene::Exposure(1.0f), scene::Exposure(10.0f));
    EXPECT_EQ(scene::Exposure(1000.0f), 1.0f);
    // A house of candles: two lux are plain light in it, and a fiftieth of one is hardly any.
    EXPECT_FLOAT_EQ(scene::Exposure(2.0f, 2.0f), scene::Exposure(100.0f));
    EXPECT_GT(scene::Exposure(0.3f, 2.0f), 0.5f);
    EXPECT_LT(scene::Exposure(0.02f, 2.0f), 0.2f);
}

TEST(PerceptionTest, NoiseIsHeardAroundTheWallNotThroughIt) {
    // A floor and a wall with a doorway far to the side: a noise just behind the wall is near in a straight
    // line, but the way around is long.
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddBox(positions, indices, {-10.0f, -0.2f, -10.0f}, {10.0f, 0.0f, 10.0f});
    AddBox(positions, indices, {-10.0f, 0.0f, -0.2f}, {6.0f, 3.0f, 0.2f});
    AddBox(positions, indices, {8.0f, 0.0f, -0.2f}, {10.0f, 3.0f, 0.2f});
    const core::Result<navigation::NavMesh> mesh = navigation::NavMesh::Build(positions, indices);
    ASSERT_TRUE(mesh.has_value());
    const scene::Noise step{.position = {0.0f, 0.0f, 1.0f}, .reach = 6.0f};
    EXPECT_TRUE(scene::Hears({}, {0.0f, 0.0f, -1.0f}, step));
    EXPECT_FALSE(scene::Hears({.mesh = &*mesh}, {0.0f, 0.0f, -1.0f}, step));
    const scene::Noise shot{.position = {0.0f, 0.0f, 1.0f}, .reach = 30.0f};
    EXPECT_TRUE(scene::Hears({.mesh = &*mesh}, {0.0f, 0.0f, -1.0f}, shot));
}

namespace {

/// Two rooms, 20 m by 10 m each, a plaster wall between them and a wooden door at x = 0, shut at first.
struct TwoRooms {
    physics::PhysicsWorld physics;
    std::optional<navigation::NavMesh> mesh;
    physics::BodyId door;
    std::map<std::uint32_t, std::string> surfaces;
    navigation::NavBox doorway{{-1.2f, -0.5f, -0.7f}, {1.2f, 2.0f, 0.7f}};

    TwoRooms() {
        std::vector<glm::vec3> walk;
        std::vector<std::uint32_t> walkIndices;
        const auto add = [&](const char* surface, const glm::vec3& low, const glm::vec3& high) {
            std::vector<glm::vec3> positions;
            std::vector<std::uint32_t> indices;
            AddBox(positions, indices, low, high);
            AddBox(walk, walkIndices, low, high);
            surfaces[physics.AddStaticMesh(positions, indices)->value] = surface;
        };
        add("wood", {-10.0f, -0.2f, -10.0f}, {10.0f, 0.0f, 10.0f});
        add("plaster", {-10.0f, 0.0f, -0.1f}, {-0.6f, 3.0f, 0.1f});
        add("plaster", {0.6f, 0.0f, -0.1f}, {10.0f, 3.0f, 0.1f});
        mesh.emplace(std::move(*navigation::NavMesh::Build(walk, walkIndices, {&doorway, 1})));
        mesh->SetBlocked(doorway.low, doorway.high, true);
        door = *physics.AddKinematicBox({0.6f, 1.05f, 0.03f}, {0.0f, 1.05f, 0.0f});
        surfaces[door.value] = "wood";
    }
    void Open() {
        physics.RemoveBody(door);
        mesh->SetBlocked(doorway.low, doorway.high, false);
    }
    [[nodiscard]] scene::SoundMaterials Materials() const {
        return [this](physics::BodyId body) {
            const auto found = surfaces.find(body.value);
            return audio::AcousticMaterialOf(found != surfaces.end() ? found->second : std::string());
        };
    }
    [[nodiscard]] bool Hears(const glm::vec3& listener, const glm::vec3& noise, float reach) const {
        return scene::Hears({.physics = &physics, .mesh = &*mesh, .materials = Materials()}, listener,
                            {.position = noise, .reach = reach});
    }
};

} // namespace

TEST(PerceptionTest, WhatStandsBetweenMufflesByWhatItIsMadeOf) {
    const auto through = [](const char* surface) { return scene::LoudnessThrough(audio::AcousticMaterialOf(surface)); };
    EXPECT_NEAR(through("wood"), 0.26f, 0.01f);
    EXPECT_LT(through("stone"), through("plaster"));
    EXPECT_LT(through("plaster"), through("wood"));
    EXPECT_LT(through("wood"), through("metal"));

    TwoRooms rooms;
    const auto between = [&](const glm::vec3& from, const glm::vec3& to, bool onlyDoors = false) {
        return scene::LoudnessBetween(rooms.physics, from, to, rooms.Materials(), onlyDoors);
    };
    EXPECT_EQ(between({3.0f, 1.0f, 1.0f}, {3.0f, 1.0f, 4.0f}), 1.0f);
    // Two faces, one wall.
    EXPECT_FLOAT_EQ(between({3.0f, 1.0f, 2.0f}, {3.0f, 1.0f, -2.0f}), through("plaster"));
    EXPECT_FLOAT_EQ(between({0.0f, 1.0f, 2.0f}, {0.0f, 1.0f, -2.0f}), through("wood"));
    EXPECT_EQ(between({3.0f, 1.0f, 2.0f}, {3.0f, 1.0f, -2.0f}, true), 1.0f);
    EXPECT_FLOAT_EQ(between({0.0f, 1.0f, 2.0f}, {0.0f, 1.0f, -2.0f}, true), through("wood"));
    // What leans on a wall is part of it; what stands away from it is one more; who stands there is nothing.
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    AddBox(positions, indices, {2.0f, 0.0f, 0.1f}, {4.0f, 2.0f, 0.3f});
    ASSERT_TRUE(rooms.physics.AddStaticMesh(positions, indices).has_value());
    static_cast<void>(rooms.physics.AddCharacter({}, {3.0f, 0.0f, 1.2f}));
    EXPECT_FLOAT_EQ(between({3.0f, 1.0f, 2.0f}, {3.0f, 1.0f, -2.0f}), through("plaster"));
    positions.clear();
    indices.clear();
    AddBox(positions, indices, {2.0f, 0.0f, -3.2f}, {4.0f, 2.0f, -3.0f});
    ASSERT_TRUE(rooms.physics.AddStaticMesh(positions, indices).has_value());
    EXPECT_FLOAT_EQ(between({3.0f, 1.0f, 2.0f}, {3.0f, 1.0f, -5.0f}), through("plaster") * through(""));
}

TEST(PerceptionTest, AShutDoorMufflesAndAnOpenOneLetsSoundRound) {
    TwoRooms rooms;
    // Steps at a run, 6 m: heard right behind the door, not across the room behind it.
    EXPECT_TRUE(rooms.Hears({0.0f, 0.0f, -0.6f}, {0.0f, 0.0f, 0.5f}, 6.0f));
    EXPECT_FALSE(rooms.Hears({0.0f, 0.0f, -2.5f}, {0.0f, 0.0f, 1.0f}, 6.0f));
    // A shot, 30 m: near the door, or the wall; not at the other end of the house.
    EXPECT_TRUE(rooms.Hears({0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 2.0f}, 30.0f));
    EXPECT_TRUE(rooms.Hears({6.0f, 0.0f, -2.0f}, {6.0f, 0.0f, 2.0f}, 30.0f));
    EXPECT_FALSE(rooms.Hears({8.0f, 0.0f, -8.0f}, {-8.0f, 0.0f, 8.0f}, 30.0f));
    rooms.Open();
    EXPECT_TRUE(rooms.Hears({0.0f, 0.0f, -2.5f}, {0.0f, 0.0f, 1.0f}, 6.0f));
    EXPECT_TRUE(rooms.Hears({8.0f, 0.0f, -8.0f}, {-8.0f, 0.0f, 8.0f}, 30.0f));
    // Round the wall, as far as the way is long.
    EXPECT_FALSE(rooms.Hears({3.0f, 0.0f, -2.0f}, {3.0f, 0.0f, 2.0f}, 6.0f));
    EXPECT_TRUE(rooms.Hears({3.0f, 0.0f, -2.0f}, {3.0f, 0.0f, 2.0f}, 9.0f));
}

TEST(PerceptionTest, ASoundGoesRoundToAShutDoorAndThroughIt) {
    // Along a stone wall, to a door that lets far more through than the wall does.
    TwoRooms rooms;
    for (auto& [body, surface] : rooms.surfaces) {
        if (surface == "plaster") {
            surface = "stone";
        }
        if (body == rooms.door.value) {
            surface = "metal";
        }
    }
    EXPECT_TRUE(rooms.Hears({2.5f, 0.0f, -2.0f}, {2.5f, 0.0f, 2.0f}, 20.0f));
    rooms.surfaces[rooms.door.value] = "stone";
    EXPECT_FALSE(rooms.Hears({2.5f, 0.0f, -2.0f}, {2.5f, 0.0f, 2.0f}, 20.0f));
}

TEST(PerceptionTest, TheChoiceKeepsItsActionUntilAnotherIsClearlyBetter) {
    scene::UtilityChooser chooser(0.1f);
    EXPECT_EQ(chooser.Choose(std::array{0.5f, 0.2f}), 0u);
    EXPECT_EQ(chooser.Choose(std::array{0.5f, 0.55f}), 0u);
    EXPECT_EQ(chooser.Choose(std::array{0.5f, 0.7f}), 1u);
}
