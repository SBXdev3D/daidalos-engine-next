// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Bodies.hpp>
#include <daidalos/scene/Ladders.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <vector>

using namespace daidalos;

namespace {

ecs::Entity AddLadder(ecs::World& world, const math::Transform& at, const scene::Ladder& ladder) {
    const ecs::Entity entity = world.Create();
    world.Add<ecs::LocalTransform>(entity, ecs::LocalTransform{at});
    world.Add<scene::Ladder>(entity, ladder);
    return entity;
}

/// A slab 4 m wide and 0.2 m thick, its middle at a height.
void AddSlab(physics::PhysicsWorld& physics, float height) {
    std::vector<glm::vec3> corners;
    for (int corner = 0; corner < 8; ++corner) {
        corners.emplace_back((corner & 1) != 0 ? 2.0f : -2.0f, height + ((corner & 2) != 0 ? 0.1f : -0.1f),
                             (corner & 4) != 0 ? 2.0f : -2.0f);
    }
    ASSERT_TRUE(physics.AddStaticMesh(corners, scene::kBoxIndices).has_value());
}

} // namespace

TEST(LaddersTest, ALadderIsWhereItsEntityIs) {
    const scene::Ladder ladder{.foot = {0.0f, 0.0f, 0.5f}, .lean = glm::radians(10.0f), .floor = 2.5f};
    const math::Transform at{.translation = {1.0f, 2.0f, 3.0f},
                             .rotation = glm::angleAxis(glm::radians(90.0f), math::kUp)};
    const animation::LadderLine line = scene::LadderInWorld(ladder, math::ToMatrix(at));
    // Turned a quarter to the left, its +Z side is on +X, and its top leans to -X.
    EXPECT_NEAR(glm::distance(line.foot, glm::vec3(1.5f, 2.0f, 3.0f)), 0.0f, 1e-5f);
    EXPECT_LT(line.along.x, -0.1f);
    EXPECT_GT(line.toward.x, 0.9f);
    EXPECT_NEAR(glm::dot(line.along, line.toward), 0.0f, 1e-5f);
    ASSERT_TRUE(line.floor.has_value());
    EXPECT_NEAR(*line.floor, 4.5f, 1e-5f);
    EXPECT_NEAR(line.rails, 0.3f + (9.5f * 0.3f), 1e-4f);
}

TEST(LaddersTest, OneGetsOnWithinReachOfAnEnd) {
    ecs::World world;
    const ecs::Entity ladder = AddLadder(world, {}, {.floor = 3.0f});
    using End = animation::Climb::End;
    const auto at = [&world](const glm::vec3& feet, const glm::vec3& facing) {
        return scene::LadderInReach(world, {feet, facing});
    };
    const auto bottom = at({0.2f, 0.0f, 0.7f}, math::kForward);
    ASSERT_TRUE(bottom.has_value());
    EXPECT_EQ(bottom->ladder, ladder);
    EXPECT_EQ(bottom->end, End::Bottom);
    EXPECT_FALSE(at({0.2f, 0.0f, 0.7f}, -math::kForward).has_value()) << "its back to the ladder";
    EXPECT_FALSE(at({0.2f, 0.0f, 2.0f}, math::kForward).has_value()) << "too far";
    // At the top one comes to the edge facing it.
    const auto top = at({0.0f, 3.0f, -0.6f}, -math::kForward);
    ASSERT_TRUE(top.has_value());
    EXPECT_EQ(top->end, End::Top);
    EXPECT_FALSE(at({0.0f, 1.5f, -0.6f}, -math::kForward).has_value()) << "between the floors";
}

TEST(LaddersTest, ThereIsRoomToStandOnAFloorWithNothingOverIt) {
    physics::PhysicsWorld physics;
    AddSlab(physics, -0.1f);
    EXPECT_TRUE(scene::RoomToStand(physics, {0.0f, 0.0f, 0.0f}, 1.7f));
    EXPECT_FALSE(scene::RoomToStand(physics, {5.0f, 0.0f, 0.0f}, 1.7f)) << "no floor";
    AddSlab(physics, 1.5f);
    EXPECT_FALSE(scene::RoomToStand(physics, {0.0f, 0.0f, 0.0f}, 1.7f)) << "a low ceiling";
}

// Whose eyes the view is has no body to pose: it climbs all the same, and its game places it (ADR-0240).
TEST(LaddersTest, ABodyThatIsNotDrawnClimbsToo) {
    ecs::World world;
    physics::PhysicsWorld physics;
    const ecs::Entity ladder = AddLadder(world, {}, {.floor = 3.0f});
    const ecs::Entity who = world.Create();
    world.Add<ecs::LocalTransform>(who, ecs::LocalTransform{{.translation = {0.0f, 1.6f, 0.7f}}});
    const animation::Standing stands{{0.0f, 0.0f, 0.7f}, math::kForward};
    ASSERT_TRUE(scene::StartClimbing(world, who, {}, {ladder, animation::Climb::End::Bottom}, stands));
    world.Get<scene::Climber>(who).places = false;
    world.Get<scene::Climber>(who).wanted = 0.6f;
    for (int frame = 0; frame < 120; ++frame) {
        scene::UpdateClimbers(world, physics, 1.0f / 60.0f);
    }
    EXPECT_GT(world.Get<scene::Climber>(who).climb.Place().feet.y, 0.2f);
    EXPECT_EQ(world.Get<ecs::LocalTransform>(who).translation.y, 1.6f);
}
