// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Components.hpp>

#include <game/world/Ladders.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>

using namespace daidalos;
using animation::Climb;

namespace {

constexpr float kFrame = 1.0f / 60.0f;
constexpr float kEyes = 1.6f;

/// A ladder of ten rungs at the origin, climbed from +Z, to a floor or against a wall, and who stands before it.
class OnALadder : public ::testing::Test {
protected:
    void Make(bool floor) {
        m_ladder = m_world.Create();
        m_world.Add<ecs::LocalTransform>(m_ladder);
        m_world.Add<ecs::WorldTransform>(m_ladder);
        m_world.Add<scene::Ladder>(m_ladder, scene::Ladder{.floor = floor ? std::optional(3.0f) : std::nullopt});
        if (floor) {
            // Behind it, its top at 3 m.
            ASSERT_TRUE(m_physics.AddKinematicBox({2.0f, 0.1f, 1.0f}, {0.0f, 2.9f, -1.1f}, {}).has_value());
        }
        m_who = m_world.Create();
        m_carrier.feet = {0.1f, 0.0f, 0.7f};
    }
    void Step(const game::ClimbWish& wish, float seconds) {
        for (float time = 0.0f; time < seconds; time += kFrame) {
            game::UpdateLadders(m_world, m_who, m_carrier, wish, kEyes, 1.0f, kFrame);
            if (const scene::Climber* climber = game::OnLadder(m_world, m_who)) {
                game::TurnOnLadder(climber->climb, m_carrier, kFrame);
            }
            scene::UpdateClimbers(m_world, m_physics, kFrame);
        }
    }
    [[nodiscard]] const Climb& TheClimb() const { return game::OnLadder(m_world, m_who)->climb; }

    ecs::World m_world;
    physics::PhysicsWorld m_physics;
    ecs::Entity m_ladder;
    ecs::Entity m_who;
    game::Carrier m_carrier;
};

} // namespace

// Got on, climbed by what is asked, and left on the floor at its top.
TEST_F(OnALadder, IsClimbedToItsTop) {
    Make(true);
    m_carrier.yaw = glm::pi<float>();
    EXPECT_FALSE(game::GetOnLadder(m_world, m_who, m_carrier)) << "with their back to it";
    m_carrier.yaw = 0.0f;
    ASSERT_TRUE(game::GetOnLadder(m_world, m_who, m_carrier));
    EXPECT_TRUE(m_carrier.climbing);
    EXPECT_FALSE(game::GetOnLadder(m_world, m_who, m_carrier)) << "on it already";
    Step({}, 3.0f);
    EXPECT_TRUE(TheClimb().Resting());
    EXPECT_EQ(TheClimb().Rung(), 0U);
    const float low = m_carrier.feet.y + kEyes + m_carrier.climbEyes.y;
    Step({.along = 1.0f}, 3.0f);
    const float risen = m_carrier.feet.y + kEyes + m_carrier.climbEyes.y - low;
    EXPECT_NEAR(risen, 3.0f * game::kClimbSpeed, 0.35f) << "the eyes rise with it";
    Step({}, 1.0f);
    EXPECT_TRUE(TheClimb().Resting()) << "the step is finished, and no more";
    Step({.along = 1.0f, .hurries = true}, 12.0f);
    EXPECT_FALSE(m_carrier.climbing);
    EXPECT_EQ(game::OnLadder(m_world, m_who), nullptr);
    EXPECT_NEAR(m_carrier.feet.y, 3.0f, 0.02f);
    EXPECT_LT(m_carrier.feet.z, -0.2f);
    EXPECT_FALSE(m_carrier.thrownOff.has_value());
    EXPECT_EQ(m_carrier.climbEyes, glm::vec3(0.0f));
}

// From the floor at its top they turn and step down onto it, and the view turns with them.
TEST_F(OnALadder, IsGotOnFromTheTop) {
    Make(true);
    m_carrier.feet = {0.0f, 3.0f, -0.6f};
    m_carrier.yaw = glm::pi<float>();
    ASSERT_TRUE(game::GetOnLadder(m_world, m_who, m_carrier));
    Step({}, 4.0f);
    ASSERT_TRUE(m_carrier.climbing);
    EXPECT_TRUE(TheClimb().Resting());
    EXPECT_NEAR(std::cos(m_carrier.yaw), 1.0f, 0.02f) << "facing the ladder";
    EXPECT_LT(m_carrier.feet.y, 2.5f);
}

// Back in a hurry slides, a jump lets go, and so does a blow.
TEST_F(OnALadder, IsLeftInThreeWays) {
    Make(false);
    const auto climbs = [this] {
        m_carrier.feet = {0.0f, 0.0f, 0.7f};
        m_carrier.yaw = 0.0f;
        ASSERT_TRUE(game::GetOnLadder(m_world, m_who, m_carrier));
        Step({.along = 1.0f}, 5.0f);
        ASSERT_TRUE(m_carrier.climbing);
        ASSERT_GE(TheClimb().Rung(), 3U);
    };
    climbs();
    Step({.along = -1.0f, .hurries = true}, 0.5f);
    EXPECT_EQ(TheClimb().Where(), Climb::Phase::Sliding);
    Step({.along = -1.0f, .hurries = true}, 1.5f);
    EXPECT_FALSE(m_carrier.climbing);
    EXPECT_NEAR(m_carrier.feet.y, 0.0f, 0.02f);

    climbs();
    Step({.letsGo = true}, kFrame * 0.5f);
    EXPECT_FALSE(m_carrier.climbing);
    ASSERT_TRUE(m_carrier.thrownOff.has_value());
    EXPECT_GT(m_carrier.thrownOff->z, 0.5f) << "away from it";
    EXPECT_GT(m_carrier.feet.y, 0.5f) << "to fall from there";

    m_carrier.thrownOff.reset();
    climbs();
    m_carrier.knockedOff = true;
    Step({}, kFrame * 0.5f);
    EXPECT_FALSE(m_carrier.climbing);
    EXPECT_TRUE(m_carrier.thrownOff.has_value());
}

// At rest they look over a shoulder, which that hand lets go for; climbing, only aside.
TEST_F(OnALadder, IsLookedFromAsANeckTurns) {
    Make(false);
    ASSERT_TRUE(game::GetOnLadder(m_world, m_who, m_carrier));
    Step({}, 3.0f);
    m_carrier.yaw = glm::radians(140.0f);
    Step({}, 1.0f);
    EXPECT_NEAR(glm::degrees(m_carrier.yaw), 140.0f, 0.5f);
    EXPECT_LT(m_carrier.climbEyes.x, -0.05f) << "over that shoulder";
    Step({.along = 1.0f}, 1.5f);
    EXPECT_LT(glm::degrees(m_carrier.yaw), 72.0f);
    EXPECT_FLOAT_EQ(game::OverShoulder(glm::radians(-60.0f)), 0.0f);
    EXPECT_GT(game::OverShoulder(glm::radians(-140.0f)), 0.7f);
}

// A saved game has them at its foot with their rung, and puts them back on it, looking where they looked.
TEST_F(OnALadder, IsSavedAndFoundAgain) {
    for (const bool floor : {false, true}) {
        Make(floor);
        m_carrier.yaw = 0.0f;
        ASSERT_TRUE(game::GetOnLadder(m_world, m_who, m_carrier));
        Step({.along = 1.0f}, 3.5f);
        Step({}, 1.0f);
        const std::uint32_t rung = TheClimb().Rung();
        ASSERT_GE(rung, 3U);
        const game::LadderPlace place = game::PlaceOnLadder(TheClimb());
        EXPECT_EQ(place.rung, rung);

        const ecs::Entity later = m_world.Create();
        game::Carrier carrier;
        carrier.feet = place.stands.feet;
        carrier.yaw = std::atan2(-place.stands.facing.x, -place.stands.facing.z);
        ASSERT_TRUE(game::BackOnLadder(m_world, later, carrier, rung));
        EXPECT_EQ(game::OnLadder(m_world, later)->climb.Rung(), rung);
        EXPECT_NEAR(glm::distance(carrier.feet, m_carrier.feet), 0.0f, 0.12f);
        m_world.Destroy(m_ladder);
        m_world.Destroy(m_who);
        m_world.Destroy(later);
        m_carrier = {};
    }
}

// Where the walker climbs to for what is out of reach from the floor: the lowest rung that will do, its eyes where they
// are once the climb rests there.
TEST_F(OnALadder, IsLookedAtFromTheLowestRungThatWillDo) {
    Make(false);
    ASSERT_TRUE(game::GetOnLadder(m_world, m_who, m_carrier));
    const glm::vec3 place(0.6f, 3.0f, 0.0f);
    const auto near = [&](const glm::vec3& eyes) { return glm::distance(eyes, place) < 1.0f; };
    const std::optional<game::LadderView> view = game::LowestView(TheClimb(), kEyes, place, near);
    ASSERT_TRUE(view.has_value());
    EXPECT_GT(view->rung, 0U);
    for (float time = 0.0f; time < 20.0f && !(TheClimb().Resting() && TheClimb().Rung() == view->rung);
         time += kFrame) {
        Step({.along = TheClimb().Rung() + 1 < view->rung || TheClimb().Resting() ? 1.0f : 0.0f}, kFrame * 0.5f);
    }
    ASSERT_EQ(TheClimb().Rung(), view->rung);
    const glm::vec3 to = place - view->eyes;
    const float angle = std::remainder(std::atan2(-to.x, -to.z) - m_carrier.yaw, glm::two_pi<float>());
    EXPECT_LT(glm::distance(game::EyesOnLadder(TheClimb(), kEyes, angle), view->eyes), 0.05f);
    EXPECT_FALSE(game::LowestView(TheClimb(), kEyes, place, [](const auto&) { return false; }).has_value())
        << "never near enough";
    EXPECT_FALSE(game::LowestView(TheClimb(), kEyes, {0.0f, 2.0f, 5.0f}, [](const auto&) { return true; }).has_value())
        << "behind their back";
}
