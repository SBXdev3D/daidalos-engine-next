// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/World.hpp>

#include <game/world/CreakingFloors.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <optional>

using namespace daidalos;

namespace {

constexpr game::Pace kWalk{.speed = 1.5f, .walk = 1.5f, .run = 4.35f};
constexpr game::Pace kRun{.speed = 4.35f, .walk = 1.5f, .run = 4.35f};
constexpr game::Pace kSlow{.speed = 0.8f, .walk = 1.5f, .run = 4.35f};
constexpr game::Pace kStill{.speed = 0.0f, .walk = 1.5f, .run = 4.35f};

/// Boards a meter wide and long about a point of a floor.
glm::mat4 Boards(const glm::vec3& middle, float degrees = 0.0f) {
    const glm::mat4 turned =
        glm::rotate(glm::translate(glm::mat4(1.0f), middle), glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(turned, glm::vec3(1.0f, 0.6f, 1.0f));
}

/// Walks in a straight line along x, a centimeter at a time, and counts the creaks.
int CreaksAlong(ecs::World& world, float from, float to, float y, const game::Pace& pace) {
    int creaks = 0;
    const float way = to > from ? 0.01f : -0.01f;
    for (int step = 0; step <= static_cast<int>((to - from) / way); ++step) {
        const glm::vec3 feet(from + (way * static_cast<float>(step)), y, 0.0f);
        creaks += game::WalkOverFloors(world, feet, pace).has_value() ? 1 : 0;
    }
    return creaks;
}

} // namespace

TEST(CreakingFloorsTest, ASlowOrCrouchedStepMakesNone) {
    EXPECT_FALSE(game::CreakOf(kSlow).has_value());
    EXPECT_FALSE(game::CreakOf(kStill).has_value());
    game::Pace crouched = kWalk;
    crouched.crouching = true;
    EXPECT_FALSE(game::CreakOf(crouched).has_value());
    EXPECT_FLOAT_EQ(game::CreakOf(kWalk).value_or(-1.0f), 0.0f);
    EXPECT_FLOAT_EQ(game::CreakOf(kRun).value_or(-1.0f), 1.0f);
}

TEST(CreakingFloorsTest, BoardsGiveOnceEachTimeTheyAreWalkedOver) {
    ecs::World world;
    world.Add<game::CreakingFloor>(world.Create(), game::MakeCreakingFloor(Boards(glm::vec3(0.0f, 4.0f, 0.0f))));
    EXPECT_EQ(CreaksAlong(world, -2.0f, 2.0f, 4.0f, kWalk), 1);
    EXPECT_EQ(CreaksAlong(world, 2.0f, -2.0f, 4.0f, kWalk), 1);
    EXPECT_EQ(CreaksAlong(world, -2.0f, 2.0f, 4.0f, kSlow), 0);
    // The floor below has none.
    EXPECT_EQ(CreaksAlong(world, -2.0f, 2.0f, 0.0f, kRun), 0);
}

TEST(CreakingFloorsTest, SpeedingUpOnBoardsMakesThemGiveAndTheirEdgeDoesNotRepeat) {
    ecs::World world;
    world.Add<game::CreakingFloor>(world.Create(), game::MakeCreakingFloor(Boards(glm::vec3(0.0f))));
    EXPECT_FALSE(game::WalkOverFloors(world, glm::vec3(0.0f), kSlow).has_value());
    EXPECT_TRUE(game::WalkOverFloors(world, glm::vec3(0.0f), kWalk).has_value());
    EXPECT_FALSE(game::WalkOverFloors(world, glm::vec3(0.0f), kRun).has_value());
    // To and fro over the edge.
    EXPECT_FALSE(game::WalkOverFloors(world, glm::vec3(0.55f, 0.0f, 0.0f), kWalk).has_value());
    EXPECT_FALSE(game::WalkOverFloors(world, glm::vec3(0.45f, 0.0f, 0.0f), kWalk).has_value());
    // Gone, and back.
    EXPECT_FALSE(game::WalkOverFloors(world, glm::vec3(0.8f, 0.0f, 0.0f), kWalk).has_value());
    EXPECT_TRUE(game::WalkOverFloors(world, glm::vec3(0.45f, 0.0f, 0.0f), kWalk).has_value());
}

TEST(CreakingFloorsTest, RunningIsLouderAndHeardFurther) {
    ecs::World world;
    const ecs::Entity boards = world.Create();
    world.Add<game::CreakingFloor>(boards, game::MakeCreakingFloor(Boards(glm::vec3(0.0f))));
    const std::optional<game::Creak> walked = game::WalkOverFloors(world, glm::vec3(0.0f), kWalk);
    world.Get<game::CreakingFloor>(boards).given = false;
    const std::optional<game::Creak> ran = game::WalkOverFloors(world, glm::vec3(0.0f), kRun);
    ASSERT_TRUE(walked.has_value());
    ASSERT_TRUE(ran.has_value());
    EXPECT_GT(ran->volume, walked->volume);
    EXPECT_GT(ran->reach, walked->reach);
    // Further than a step, less far than a shot.
    EXPECT_GT(walked->reach, 6.0f);
    EXPECT_LT(ran->reach, 30.0f);
}

TEST(CreakingFloorsTest, TurnedBoardsAreWhereTheyLie) {
    const game::CreakingFloor turned = game::MakeCreakingFloor(Boards(glm::vec3(3.0f, 0.0f, 0.0f), 45.0f));
    EXPECT_TRUE(game::IsOn(turned, glm::vec3(3.65f, 0.0f, 0.0f)));
    EXPECT_FALSE(game::IsOn(turned, glm::vec3(3.45f, 0.0f, 0.45f)));
    EXPECT_TRUE(game::IsOn(turned, glm::vec3(3.45f, 0.0f, 0.45f), 0.2f));
}
