// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Movers.hpp>
#include <daidalos/scene/Systems.hpp>

#include <game/world/Lifts.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

using namespace daidalos;
using game::Lift;
using game::LiftAnswer;
using game::LiftDoor;
using game::LiftEvent;
using Kind = game::LiftEvent::Kind;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr std::array<float, 4> kFloors{0.0f, 3.0f, 6.0f, 9.0f};

std::vector<glm::vec3> Corners(const glm::vec3& low, const glm::vec3& high) {
    std::vector<glm::vec3> corners;
    for (int corner = 0; corner < 8; ++corner) {
        corners.emplace_back((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                             (corner & 4) != 0 ? high.z : low.z);
    }
    return corners;
}

using Values = decltype(scene::Tags::values);

/// A lift of three landings, 3 m apart, whose floor is at the ground's height, stepped as a game does. Its doors, if
/// it has any, are across z = 1.
class LiftsTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(m_physics.AddStaticMesh(Corners({-10.0f, -1.2f, -10.0f}, {10.0f, -0.2f, 10.0f}), scene::kBoxIndices)
                        .has_value());
    }
    void Make(const Values& values = {}, int landings = 3) {
        m_lift = m_world.Create();
        m_world.Add<ecs::LocalTransform>(m_lift);
        m_world.Add<scene::NodeName>(m_lift, scene::NodeName{"Lift"});
        scene::Mover mover{.speed = 1.5f, .acceleration = 1.0f, .wait = 0.5f};
        for (int stop = 1; stop < landings; ++stop) {
            mover.stops.push_back({.offset = {0.0f, 3.0f * static_cast<float>(stop), 0.0f}});
        }
        scene::AddMover(m_world, m_lift, mover);
        ASSERT_TRUE(scene::AddCarriedMesh(m_world, m_physics, m_lift,
                                          Corners({-1.0f, -0.1f, -1.0f}, {1.0f, 0.0f, 1.0f}), scene::kBoxIndices,
                                          "metal")
                        .has_value());
        ASSERT_TRUE(game::AddLiftPart(m_world, m_lift, {.kind = "lift", .values = values}));
    }
    /// A leaf across the doorway: the car's without a stop, or a landing's.
    ecs::Entity AddDoor(std::optional<int> stop) {
        const ecs::Entity door = m_world.Create();
        const float height = stop.has_value() ? 3.0f * static_cast<float>(*stop) : 0.0f;
        m_world.Add<ecs::LocalTransform>(
            door, ecs::LocalTransform{{.translation = {0.0f, height, stop.has_value() ? 1.1f : 0.95f}}});
        if (!stop.has_value()) {
            EXPECT_TRUE(m_world.SetParent(door, m_lift).has_value());
        }
        EXPECT_TRUE(scene::AddCarriedMesh(m_world, m_physics, door,
                                          Corners({-0.6f, 0.02f, -0.03f}, {0.6f, 2.1f, 0.03f}), scene::kBoxIndices,
                                          "metal")
                        .has_value());
        Values values{{"travel", "1.2,0,0"}, {"lift", "Lift"}};
        if (stop.has_value()) {
            values["stop"] = std::to_string(*stop);
        }
        EXPECT_TRUE(game::AddLiftPart(m_world, door, {.kind = "lift_door", .values = values}));
        return door;
    }
    ecs::Entity AddButton(std::optional<int> stop, bool inside = false) {
        const ecs::Entity button = m_world.Create();
        m_world.Add<ecs::LocalTransform>(button);
        if (inside) {
            EXPECT_TRUE(m_world.SetParent(button, m_lift).has_value());
        }
        Values values{{"lift", "Lift"}};
        if (stop.has_value()) {
            values["stop"] = std::to_string(*stop);
        }
        EXPECT_TRUE(game::AddLiftPart(m_world, button, {.kind = "lift_button", .values = values}));
        return button;
    }
    void Step() {
        std::vector<scene::MoverEvent> moved;
        scene::UpdateMovers(m_world, m_physics, kStep, moved);
        game::StepLifts(m_world, m_physics, m_power, m_standing, kStep, m_events);
        scene::SyncKinematicBodies(m_world, m_physics, kStep);
        m_physics.Step(kStep);
        // Whatever happens, it moves with its doors shut.
        if (State().speed != 0.0f) {
            EXPECT_EQ(TheLift().open, 0.0f);
        }
    }
    void Run(float seconds) {
        for (int step = 0; step < static_cast<int>(std::round(seconds / kStep)); ++step) {
            Step();
        }
    }
    /// Runs until something happens, at most this long.
    bool RunUntil(Kind kind, float seconds = 20.0f) {
        const std::size_t before = m_events.size();
        for (float time = 0.0f; time < seconds; time += kStep) {
            Step();
            if (std::any_of(m_events.begin() + static_cast<std::ptrdiff_t>(before), m_events.end(),
                            [kind](const LiftEvent& event) { return event.kind == kind; })) {
                return true;
            }
        }
        return false;
    }
    LiftAnswer Press(ecs::Entity button) { return game::PressLiftButton(m_world, button, m_carrier, m_power); }
    [[nodiscard]] float Height() { return m_world.Get<ecs::LocalTransform>(m_lift).translation.y; }
    [[nodiscard]] Lift& TheLift() { return m_world.Get<Lift>(m_lift); }
    [[nodiscard]] scene::MoverState& State() { return m_world.Get<scene::MoverState>(m_lift); }

    ecs::World m_world;
    physics::PhysicsWorld m_physics;
    scene::PowerCircuits m_power;
    game::Carrier m_carrier;
    ecs::Entity m_lift;
    std::vector<glm::vec3> m_standing;
    std::vector<LiftEvent> m_events;
};

} // namespace

TEST(NextLandingTest, ServesThoseOnItsWayThenThoseBehind) {
    bool up = true;
    std::vector<bool> calls{true, false, true, true};
    EXPECT_EQ(game::NextLanding(calls, kFloors, 3.0f, 0.0f, 1.0f, up), 2U);
    calls[2] = false;
    EXPECT_EQ(game::NextLanding(calls, kFloors, 6.0f, 0.0f, 1.0f, up), 3U);
    calls[3] = false;
    EXPECT_TRUE(up);
    EXPECT_EQ(game::NextLanding(calls, kFloors, 9.0f, 0.0f, 1.0f, up), 0U);
    EXPECT_FALSE(up);
    calls[0] = false;
    EXPECT_FALSE(game::NextLanding(calls, kFloors, 0.0f, 0.0f, 1.0f, up).has_value());
}

TEST(NextLandingTest, StopsOnTheWayOnlyWhereItStillCan) {
    bool up = true;
    const std::vector<bool> calls{false, true, false, true};
    // At 2 m/s it needs 2 m: from 0.9 m it can, from 1.5 it cannot, and comes back for it.
    EXPECT_EQ(game::NextLanding(calls, kFloors, 0.9f, 2.0f, 1.0f, up), 1U);
    EXPECT_EQ(game::NextLanding(calls, kFloors, 1.5f, 2.0f, 1.0f, up), 3U);
    EXPECT_TRUE(up);
}

TEST_F(LiftsTest, ComesWhenCalledOpensAndShuts) {
    Make();
    const ecs::Entity car = AddDoor(std::nullopt);
    const ecs::Entity ground = AddDoor(0);
    const ecs::Entity first = AddDoor(1);
    const ecs::Entity call = AddButton(1);
    game::JoinLifts(m_world);
    Run(1.0f);
    EXPECT_EQ(Height(), 0.0f);
    EXPECT_EQ(Press(call), LiftAnswer::Called);
    EXPECT_TRUE(RunUntil(Kind::DoorsOpen));
    EXPECT_NEAR(Height(), 3.0f, 1e-3f);
    Run(2.0f);
    // The car's door and that landing's, and no other's.
    EXPECT_NEAR(m_world.Get<ecs::LocalTransform>(car).translation.x, 1.2f, 1e-3f);
    EXPECT_NEAR(m_world.Get<ecs::LocalTransform>(first).translation.x, 1.2f, 1e-3f);
    EXPECT_EQ(m_world.Get<ecs::LocalTransform>(ground).translation.x, 0.0f);
    EXPECT_TRUE(RunUntil(Kind::DoorsClose, 5.0f));
    Run(2.0f);
    EXPECT_EQ(TheLift().open, 0.0f);
    // It stays there, and opens again for who calls it where it stands.
    EXPECT_EQ(Press(call), LiftAnswer::Called);
    EXPECT_TRUE(RunUntil(Kind::DoorsOpen, 0.1f));
}

TEST_F(LiftsTest, ServesTheCallsMadeOnItsWay) {
    Make();
    AddDoor(std::nullopt);
    const ecs::Entity top = AddButton(2, true);
    const ecs::Entity first = AddButton(1);
    game::JoinLifts(m_world);
    Press(top);
    ASSERT_TRUE(RunUntil(Kind::Left));
    Run(0.5f);
    Press(first);
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 3.0f, 1e-3f);
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 6.0f, 1e-3f);
}

TEST_F(LiftsTest, ItsDoorsCloseOnNoOne) {
    Make();
    AddDoor(std::nullopt);
    AddDoor(0);
    const ecs::Entity top = AddButton(2, true);
    const ecs::Entity call = AddButton(0);
    game::JoinLifts(m_world);
    Press(call);
    Run(2.0f);
    ASSERT_EQ(TheLift().open, 1.0f);
    // Someone in the doorway: it waits as long as they stand there.
    m_standing = {{0.1f, 0.0f, 1.0f}};
    Press(top);
    Run(10.0f);
    EXPECT_EQ(TheLift().open, 1.0f);
    m_standing = {{0.1f, 0.0f, 0.0f}};
    ASSERT_TRUE(RunUntil(Kind::DoorsClose, 0.5f));
    Run(0.5f);
    // They come back as it closes: it opens again.
    m_standing = {{0.1f, 0.0f, 1.0f}};
    ASSERT_TRUE(RunUntil(Kind::DoorsOpen, 0.1f));
    m_standing.clear();
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 6.0f, 1e-3f);
}

TEST_F(LiftsTest, ItsDoorsCrushNoCrate) {
    Make();
    AddDoor(std::nullopt);
    const ecs::Entity call = AddButton(0);
    game::JoinLifts(m_world);
    Press(call);
    Run(2.0f);
    ASSERT_EQ(TheLift().open, 1.0f);
    // A crate in the doorway, against its jamb: the leaf comes from the other side.
    ASSERT_TRUE(
        m_physics.AddStaticMesh(Corners({-0.8f, 0.0f, 0.5f}, {-0.6f, 2.0f, 1.4f}), scene::kBoxIndices).has_value());
    ASSERT_TRUE(m_physics.AddDynamicBox(glm::vec3(0.3f), 20.0f, math::Transform{.translation = {-0.28f, 0.31f, 0.95f}})
                    .has_value());
    Run(10.0f);
    EXPECT_GT(std::count_if(m_events.begin(), m_events.end(),
                            [](const LiftEvent& event) { return event.kind == Kind::DoorsOpen; }),
              1);
    EXPECT_GT(TheLift().open, 0.3f);
}

TEST_F(LiftsTest, APlatformGoesToItsOtherLanding) {
    Make({}, 2);
    const ecs::Entity onIt = AddButton(std::nullopt, true);
    const ecs::Entity ground = AddButton(0);
    game::JoinLifts(m_world);
    Press(onIt);
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 3.0f, 1e-3f);
    // Called back at once, it leaves who rode the time to step off.
    Press(ground);
    Run(3.0f);
    EXPECT_NEAR(Height(), 3.0f, 1e-3f);
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 0.0f, 1e-3f);
    Run(5.0f);
    // And no longer than that from a stand.
    Press(onIt);
    ASSERT_TRUE(RunUntil(Kind::Left, 0.1f));
}

TEST_F(LiftsTest, ItsSoundsFillWhatItCarries) {
    // ADR-0234: its floor, 2 m by 2, and the car's door, wherever it is.
    Make();
    AddDoor(std::nullopt);
    game::JoinLifts(m_world);
    Run(0.1f);
    const auto bounds = scene::CarriedBounds(m_world, m_physics, m_lift);
    ASSERT_TRUE(bounds.has_value());
    EXPECT_NEAR(bounds->first.x, -1.0f, 0.06f);
    EXPECT_NEAR(bounds->second.z, 1.0f, 0.06f);
    EXPECT_NEAR(bounds->first.y, Height() - 0.1f, 0.06f);
    EXPECT_NEAR(bounds->second.y, Height() + 2.1f, 0.06f);
    EXPECT_FALSE(scene::CarriedBounds(m_world, m_physics, m_world.Create()).has_value());
}

TEST_F(LiftsTest, StandsWithoutPowerAndGoesOn) {
    Make({{"power", "workshop"}});
    AddDoor(std::nullopt);
    const ecs::Entity top = AddButton(2, true);
    game::JoinLifts(m_world);
    m_power.Set("workshop", false, 0.0);
    EXPECT_EQ(Press(top), LiftAnswer::NoPower);
    m_power.Set("workshop", true, 0.0);
    EXPECT_EQ(Press(top), LiftAnswer::Called);
    ASSERT_TRUE(RunUntil(Kind::Left));
    Run(2.0f);
    m_power.Set("workshop", false, 0.0);
    Run(5.0f);
    const float height = Height();
    EXPECT_GT(height, 0.5f);
    EXPECT_LT(height, 5.0f);
    Run(5.0f);
    EXPECT_EQ(Height(), height);
    EXPECT_EQ(TheLift().open, 0.0f);
    m_power.Set("workshop", true, 0.0);
    ASSERT_TRUE(RunUntil(Kind::DoorsOpen));
    EXPECT_NEAR(Height(), 6.0f, 1e-3f);
}

TEST_F(LiftsTest, AsksForItsKey) {
    Make({{"key", "lift"}});
    const ecs::Entity call = AddButton(1);
    game::JoinLifts(m_world);
    EXPECT_EQ(Press(call), LiftAnswer::Locked);
    m_carrier.keys.emplace_back("lift");
    EXPECT_EQ(Press(call), LiftAnswer::Called);
}

TEST_F(LiftsTest, BlockedItGoesBackAndOpens) {
    Make();
    AddDoor(std::nullopt);
    const ecs::Entity top = AddButton(2, true);
    game::JoinLifts(m_world);
    // Something fixed above a loose crate on it: the crate has nowhere to go.
    ASSERT_TRUE(
        m_physics.AddStaticMesh(Corners({-1.0f, 2.0f, -1.0f}, {1.0f, 2.2f, 1.0f}), scene::kBoxIndices).has_value());
    ASSERT_TRUE(m_physics.AddDynamicBox(glm::vec3(0.4f), 20.0f, math::Transform{.translation = {0.0f, 0.41f, 0.0f}})
                    .has_value());
    Press(top);
    ASSERT_TRUE(RunUntil(Kind::Blocked));
    ASSERT_TRUE(RunUntil(Kind::DoorsOpen));
    EXPECT_NEAR(Height(), 0.0f, 1e-3f);
}

TEST_F(LiftsTest, ASequencesRideWaitsForItsDoors) {
    Make();
    AddDoor(std::nullopt);
    const ecs::Entity call = AddButton(0);
    game::JoinLifts(m_world);
    Press(call);
    Run(2.0f);
    ASSERT_EQ(TheLift().open, 1.0f);
    ASSERT_TRUE(scene::SendMover(m_world, m_lift, 2));
    ASSERT_TRUE(RunUntil(Kind::Left));
    Run(1.0f);
    // And one on its way is a call as any other.
    ASSERT_TRUE(scene::SendMover(m_world, m_lift, 0));
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 0.0f, 1e-3f);
}

TEST_F(LiftsTest, IsSavedOnItsWay) {
    Make();
    AddDoor(std::nullopt);
    const ecs::Entity top = AddButton(2, true);
    game::JoinLifts(m_world);
    Press(top);
    ASSERT_TRUE(RunUntil(Kind::Left));
    Run(1.0f);
    scene::SaveData data;
    game::SaveLift(TheLift(), "lift.Lift", data);
    const float along = State().along;

    // As a level just built: at its first stop, called by no one.
    TheLift() = Lift{.calls = std::vector<bool>(3, false), .hasDoors = true};
    scene::PlaceMover(m_world, m_lift, along);
    game::LoadLift(TheLift(), "lift.Lift", data);
    ASSERT_TRUE(RunUntil(Kind::Arrived));
    EXPECT_NEAR(Height(), 6.0f, 1e-3f);
}

TEST_F(LiftsTest, IsOnTheMapWhereItStops) {
    Make();
    const std::vector<glm::vec3> landings = game::LiftLandings(m_world);
    ASSERT_EQ(landings.size(), 3U);
    EXPECT_NEAR(landings[2].y, 6.0f, 1e-5f);
}
