// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Movers.hpp>
#include <daidalos/scene/Systems.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace daidalos;
using scene::MoverEvent;
using scene::MoverState;
using Kind = scene::MoverEvent::Kind;

namespace {

constexpr float kStep = 1.0f / 60.0f;

std::vector<glm::vec3> Corners(const glm::vec3& low, const glm::vec3& high) {
    std::vector<glm::vec3> corners;
    for (int corner = 0; corner < 8; ++corner) {
        corners.emplace_back((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                             (corner & 4) != 0 ? high.z : low.z);
    }
    return corners;
}

scene::Mover Lift() {
    return {.stops = {{.offset = {0.0f, 3.0f, 0.0f}}, {.offset = {0.0f, 6.0f, 0.0f}}}, .wait = 0.5f};
}

/// A floor at 0, and a mover whose slab of 2 by 2 meters stands 1 m over it, stepped as a scene does.
class MoversTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(m_physics.AddStaticMesh(Corners({-10.0f, -1.0f, -10.0f}, {10.0f, 0.0f, 10.0f}), scene::kBoxIndices)
                        .has_value());
    }
    void Make(const scene::Mover& mover, const math::Transform& at = {.translation = {0.0f, 1.0f, 0.0f}}) {
        m_mover = m_world.Create();
        m_world.Add<ecs::LocalTransform>(m_mover, ecs::LocalTransform{at});
        scene::AddMover(m_world, m_mover, mover);
        ASSERT_TRUE(scene::AddCarriedMesh(m_world, m_physics, m_mover,
                                          Corners({-1.0f, -0.1f, -1.0f}, {1.0f, 0.1f, 1.0f}), scene::kBoxIndices,
                                          "metal")
                        .has_value());
    }
    void Step() {
        const glm::vec3 before = At();
        scene::UpdateMovers(m_world, m_physics, kStep, m_events);
        scene::SyncKinematicBodies(m_world, m_physics, kStep);
        if (!m_rider.IsNull()) {
            m_physics.MoveCharacter(m_rider, {0.0f, m_physics.IsOnGround(m_rider) ? 0.0f : -1.0f, 0.0f}, kStep);
        }
        m_physics.Step(kStep);
        const glm::vec3 velocity = (At() - before) / kStep;
        m_fastest = std::max(m_fastest, glm::length(velocity));
        m_hardest = std::max(m_hardest, glm::length(velocity - m_velocity) / kStep);
        m_velocity = velocity;
    }
    void Run(float seconds) {
        for (int step = 0; step < static_cast<int>(std::round(seconds / kStep)); ++step) {
            Step();
        }
    }
    /// Runs until it stands, at most this long.
    float RunToAStand(float seconds = 60.0f) {
        float time = 0.0f;
        while (time < seconds && (State().to.has_value() || State().speed != 0.0f)) {
            Step();
            time += kStep;
        }
        return time;
    }
    [[nodiscard]] glm::vec3 At() const { return m_world.Get<ecs::LocalTransform>(m_mover).translation; }
    [[nodiscard]] const MoverState& State() const { return m_world.Get<MoverState>(m_mover); }
    /// What it did, as "L0 A2".
    [[nodiscard]] std::string Did() {
        std::string did;
        for (const MoverEvent& event : m_events) {
            did += event.kind == Kind::Left ? 'L' : event.kind == Kind::Arrived ? 'A' : 'B';
            did += std::to_string(event.stop) + ' ';
        }
        m_events.clear();
        return did;
    }

    ecs::World m_world;
    physics::PhysicsWorld m_physics;
    ecs::Entity m_mover;
    physics::CharacterHandle m_rider;
    std::vector<MoverEvent> m_events;
    glm::vec3 m_velocity{0.0f};
    float m_fastest = 0.0f;
    float m_hardest = 0.0f;
};

} // namespace

TEST_F(MoversTest, GoesToAStopThroughAnotherAndStopsThere) {
    Make(Lift());
    Run(1.0f);
    EXPECT_EQ(At().y, 1.0f) << "it stands until it is sent";
    ASSERT_TRUE(scene::SendMover(m_world, m_mover, 2));
    const float time = RunToAStand();
    EXPECT_EQ(At(), glm::vec3(0.0f, 7.0f, 0.0f));
    // 6 m at 1.5 m/s, and 1.5 s of starting and stopping.
    EXPECT_NEAR(time, 5.5f, 0.15f);
    EXPECT_NEAR(m_fastest, 1.5f, 0.01f);
    EXPECT_LT(m_hardest, 1.6f);
    EXPECT_EQ(Did(), "L0 A2 ");
    EXPECT_FALSE(scene::SendMover(m_world, m_mover, 3));
    EXPECT_TRUE(scene::SendMover(m_world, m_mover, 2)) << "it is there";
    EXPECT_FALSE(State().to.has_value());
    EXPECT_FALSE(scene::SendMover(m_world, m_world.Create(), 0));
}

TEST_F(MoversTest, IsSentElsewhereOnItsWay) {
    Make(Lift());
    scene::SendMover(m_world, m_mover, 2);
    Run(3.0f);
    scene::SendMover(m_world, m_mover, 0);
    RunToAStand();
    EXPECT_EQ(At().y, 1.0f);
    // To a stop it is about to pass: past it if it must, and back.
    scene::SendMover(m_world, m_mover, 2);
    while (At().y < 3.8f) {
        Step();
    }
    scene::SendMover(m_world, m_mover, 1);
    RunToAStand();
    EXPECT_EQ(At().y, 4.0f);
    // It brakes harder there, by half.
    EXPECT_LT(m_hardest, 1.75f);
}

TEST_F(MoversTest, HaltsBetweenStopsAndGoesOnWhenSent) {
    Make(Lift());
    scene::SendMover(m_world, m_mover, 1);
    Run(1.5f);
    EXPECT_TRUE(scene::HaltMover(m_world, m_mover));
    RunToAStand();
    const float height = At().y;
    EXPECT_GT(height, 1.5f);
    EXPECT_LT(height, 3.9f);
    Run(3.0f);
    EXPECT_EQ(At().y, height);
    scene::SendMover(m_world, m_mover, 1);
    RunToAStand();
    EXPECT_EQ(At().y, 4.0f);
    EXPECT_LT(m_hardest, 1.6f);
}

TEST_F(MoversTest, IsHeldAtAStopUntilItIsLetGo) {
    Make(Lift());
    m_world.Get<MoverState>(m_mover).held = true;
    scene::SendMover(m_world, m_mover, 1);
    Run(2.0f);
    EXPECT_EQ(scene::StopStoodAt(m_world.Get<scene::Mover>(m_mover), State()), 0U);
    EXPECT_EQ(State().to, 1U);
    m_world.Get<MoverState>(m_mover).held = false;
    Run(1.0f);
    EXPECT_FALSE(scene::StopStoodAt(m_world.Get<scene::Mover>(m_mover), State()).has_value());
    RunToAStand();
    EXPECT_EQ(scene::StopStoodAt(m_world.Get<scene::Mover>(m_mover), State()), 1U);
}

TEST_F(MoversTest, StandsAtACornerAndTurns) {
    const glm::quat quarter = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    Make({.stops = {{.offset = {0.0f, 2.0f, 0.0f}},
                    {.offset = {3.0f, 2.0f, 0.0f}},
                    {.offset = {3.0f, 2.0f, 0.0f}, .turn = quarter}}});
    EXPECT_NEAR(scene::StopsAlong(m_world.Get<scene::Mover>(m_mover)).back(), 2.0f + 3.0f + glm::radians(90.0f), 1e-3f);
    scene::SendMover(m_world, m_mover, 3);
    while (At().x == 0.0f) {
        Step();
        ASSERT_TRUE(State().to.has_value());
    }
    EXPECT_LT(glm::length(m_velocity), 0.1f) << "it does not take the corner at speed";
    RunToAStand();
    EXPECT_NEAR(glm::distance(At(), glm::vec3(3.0f, 3.0f, 0.0f)), 0.0f, 1e-4f);
    EXPECT_GT(std::abs(glm::dot(m_world.Get<ecs::LocalTransform>(m_mover).rotation, quarter)), 0.99999f);
    EXPECT_EQ(Did(), "L0 A3 ");
    // The little speed left at the corner turns with it.
    EXPECT_LT(m_hardest, 2.1f);
}

TEST_F(MoversTest, CyclesByItself) {
    scene::Mover mover = Lift();
    mover.cycle = true;
    Make(mover);
    Run(22.0f);
    const std::string did = Did();
    EXPECT_EQ(did.substr(0, 30), "L0 A1 L1 A2 L2 A1 L1 A0 L0 A1 ") << did;
    scene::HaltMover(m_world, m_mover);
    RunToAStand();
    const float height = At().y;
    Run(5.0f);
    EXPECT_EQ(At().y, height) << "halted, it stays";
}

TEST_F(MoversTest, CarriesWhoAndWhatIsOnItAndUnderItInTheHierarchy) {
    Make(Lift());
    // A door of the car, hung a meter over its floor, and a crate and someone on it.
    const ecs::Entity door = m_world.Create();
    m_world.Add<ecs::LocalTransform>(door, ecs::LocalTransform{{.translation = {0.9f, 1.0f, 0.0f}}});
    ASSERT_TRUE(m_world.SetParent(door, m_mover).has_value());
    ASSERT_EQ(scene::MoverOf(m_world, door), m_mover);
    ASSERT_TRUE(scene::AddCarriedMesh(m_world, m_physics, door, Corners({-0.05f, -0.9f, -0.9f}, {0.05f, 0.9f, 0.9f}),
                                      scene::kBoxIndices, "metal")
                    .has_value());
    const auto crate = m_physics.AddDynamicBox(glm::vec3(0.2f), 10.0f, {.translation = {-0.5f, 1.31f, 0.5f}});
    ASSERT_TRUE(crate.has_value());
    m_rider = m_physics.AddCharacter({}, {-0.2f, 1.12f, -0.4f});
    // Long enough for what can sleep to sleep.
    Run(5.0f);
    const float feet = m_physics.CharacterPosition(m_rider).y - At().y;
    const float box = m_physics.BodyPosition(*crate).y - At().y;
    for (const std::uint32_t stop : {2U, 0U}) {
        scene::SendMover(m_world, m_mover, stop);
        while (State().to.has_value()) {
            Step();
            ASSERT_NEAR(m_physics.CharacterPosition(m_rider).y - At().y, feet, 0.003f);
            ASSERT_NEAR(m_physics.BodyPosition(*crate).y - At().y, box, 0.02f);
            ASSERT_NEAR(m_physics.BodyPosition(m_world.Get<scene::KinematicBody>(door).id).y - At().y, 1.0f, 1e-3f);
        }
    }
    EXPECT_EQ(Did(), "L0 A2 L2 A0 ");
}

TEST_F(MoversTest, GoesBackFromWhoIsUnderIt) {
    Make(Lift());
    scene::SendMover(m_world, m_mover, 1);
    RunToAStand();
    EXPECT_EQ(Did(), "L0 A1 ");
    m_rider = m_physics.AddCharacter({}, {0.0f, 0.03f, 0.0f});
    scene::SendMover(m_world, m_mover, 0);
    float lowest = At().y;
    for (int step = 0; step < 600 && State().to.has_value(); ++step) {
        Step();
        lowest = std::min(lowest, At().y);
    }
    // Her head is at 1.85 m, and the slab's bottom 10 cm under its middle.
    EXPECT_NEAR(lowest, 1.97f, 0.05f);
    EXPECT_EQ(At().y, 4.0f);
    EXPECT_EQ(Did(), "L1 B0 A1 ");
    EXPECT_NEAR(m_physics.CharacterPosition(m_rider).y, 0.02f, 0.03f);
    // And comes down once she has gone.
    m_physics.SetCharacterPosition(m_rider, {4.0f, 0.03f, 0.0f});
    scene::SendMover(m_world, m_mover, 0);
    RunToAStand();
    EXPECT_EQ(At().y, 1.0f);
}

TEST_F(MoversTest, TakesItsPlaceUnderAParentThatIsTurnedAndScaled) {
    const ecs::Entity holder = m_world.Create();
    const math::Transform placed{.translation = {5.0f, 2.0f, 0.0f},
                                 .rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f)),
                                 .scale = glm::vec3(2.0f)};
    m_world.Add<ecs::LocalTransform>(holder, ecs::LocalTransform{placed});
    const ecs::Entity child = m_world.Create();
    m_world.Add<ecs::LocalTransform>(child, ecs::LocalTransform{{.translation = {1.0f, 0.0f, 0.0f}}});
    ASSERT_TRUE(m_world.SetParent(child, holder).has_value());
    const math::Transform pose = scene::WorldPose(m_world, child);
    EXPECT_NEAR(glm::distance(pose.translation, glm::vec3(5.0f, 2.0f, -2.0f)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::distance(pose.scale, glm::vec3(2.0f)), 0.0f, 1e-5f);
    EXPECT_GT(std::abs(glm::dot(pose.rotation, placed.rotation)), 0.99999f);
}
