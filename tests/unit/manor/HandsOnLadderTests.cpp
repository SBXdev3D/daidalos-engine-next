// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/math/Axes.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <initializer_list>

#include "HandsOnLadder.hpp"

using namespace daidalos;
using animation::Grip;
using animation::Hold;

namespace {

constexpr glm::quat kLevel{1.0f, 0.0f, 0.0f, 0.0f};

} // namespace

// What she holds is in her palm, not at her wrist, and her two hands are each other's mirror.
TEST(HandsOnLadder, HoldWhatTheClimbSays) {
    const glm::vec3 left{-0.2f, 1.3f, 0.5f};
    const glm::vec3 right{0.2f, 1.3f, 0.5f};
    for (const Hold hold : {Hold::Rung, Hold::Rail}) {
        const Grip mine{.at = {-0.16f, 1.4f, 0.0f}, .hold = hold, .weight = 1.0f, .closed = 1.0f};
        Grip other = mine;
        other.at.x = -mine.at.x;
        const manor::ArmOnLadder a = manor::HoldLadder(mine, false, left, kLevel);
        const manor::ArmOnLadder b = manor::HoldLadder(other, true, right, kLevel);
        EXPECT_GT(glm::distance(a.wrist, mine.at), 0.04f);
        EXPECT_LT(glm::distance(a.wrist, mine.at), 0.10f);
        // The fingers go ahead of the wrist, and up with the forearm, which comes from below.
        const glm::vec3 fingers = a.hand * math::kUp;
        EXPECT_GT(glm::dot(fingers, math::kForward), 0.5f);
        EXPECT_GT(fingers.y, 0.15f);
        EXPECT_NEAR(glm::distance(fingers * glm::vec3(-1.0f, 1.0f, 1.0f), b.hand * math::kUp), 0.0f, 1e-3f);
        EXPECT_NEAR(a.wrist.x, -b.wrist.x, 1e-4f);
        EXPECT_NEAR(a.wrist.y, b.wrist.y, 1e-4f);
        EXPECT_NEAR(a.wrist.z, b.wrist.z, 1e-4f);
        EXPECT_LT(a.elbow.x, left.x) << "out to its own side";
        EXPECT_GT(b.elbow.x, right.x);
    }
}

// One that the climb does not have yet hangs by her side, out of her view.
TEST(HandsOnLadder, HangWhenTheyHoldNothing) {
    const glm::vec3 shoulder{0.2f, 1.3f, 0.5f};
    const manor::ArmOnLadder arm = manor::HoldLadder({}, true, shoulder, kLevel);
    EXPECT_LT(arm.wrist.y, shoulder.y - 0.4f);
    EXPECT_LT(arm.wrist.z, shoulder.z) << "before her, out of a look over that shoulder";
    EXPECT_LT(arm.elbow.y, shoulder.y - 0.4f);
}

TEST(HandsOnLadder, TheirFingersOpenAndClose) {
    Grip grip{.hold = Hold::Rung, .weight = 1.0f, .closed = 1.0f};
    EXPECT_EQ(manor::FingersOn(grip, false), "grip_rung_l");
    EXPECT_EQ(manor::FingersOn(grip, true), "grip_rung_r");
    grip.hold = Hold::Rail;
    EXPECT_EQ(manor::FingersOn(grip, true), "grip_rail_r");
    grip.closed = 0.2f;
    EXPECT_EQ(manor::FingersOn(grip, false), "grip_open_l");
}
