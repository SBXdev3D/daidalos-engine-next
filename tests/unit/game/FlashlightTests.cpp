// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Flashlight.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using game::FlashlightState;

namespace {

TEST(Flashlight, TheBeamTrailsATurnAndCatchesUp) {
    FlashlightState state;
    game::SwayFlashlight(state, 0.1f, 0.0f, 0.0f, 1.0f / 60.0f);
    EXPECT_LT(state.lag.x, -0.05f) << "Turned right, the hand is still left of the aim";
    for (int frame = 0; frame < 60; ++frame) {
        game::SwayFlashlight(state, 0.0f, 0.0f, 0.0f, 1.0f / 60.0f);
    }
    EXPECT_NEAR(state.lag.x, 0.0f, 0.005f) << "A second later, it has caught up";
    EXPECT_GE(state.lag.x, -0.005f) << "Without swinging far past";
}

TEST(Flashlight, AFastSpinIsHeldWithinReach) {
    FlashlightState state;
    game::SwayFlashlight(state, 3.0f, -3.0f, 0.0f, 1.0f / 60.0f);
    EXPECT_LE(std::abs(state.lag.x), 0.14f);
    EXPECT_LE(std::abs(state.lag.y), 0.14f);
}

TEST(Flashlight, WalkingSwaysTheBeamAndStandingDoesNot) {
    FlashlightState standing;
    FlashlightState walking;
    float moved = 0.0f;
    for (int frame = 0; frame < 120; ++frame) {
        game::SwayFlashlight(standing, 0.0f, 0.0f, 0.0f, 1.0f / 60.0f);
        game::SwayFlashlight(walking, 0.0f, 0.0f, 4.0f, 1.0f / 60.0f);
        moved = std::max(moved, std::abs(game::FlashlightAim(walking).y));
    }
    EXPECT_EQ(game::FlashlightAim(standing).y, 0.0f);
    EXPECT_GT(moved, 0.005f);
}

TEST(Flashlight, OnHerChestItStaysOnHerBodyWhateverWaySheLooks) {
    const glm::vec3 forward{0.0f, 0.0f, -1.0f};
    const auto worn = [](float pitch) {
        const glm::quat eyes = glm::angleAxis(pitch, glm::vec3(1.0f, 0.0f, 0.0f));
        const game::BeamPlace place = game::ChestBeam(eyes, pitch, {0.0f, 0.0f}, {0.0f, 0.0f});
        // From the space of her eyes to that of her body.
        return game::BeamPlace{.position = eyes * place.position, .rotation = eyes * place.rotation};
    };
    const game::BeamPlace level = worn(0.0f);
    const game::BeamPlace down = worn(-1.0f);
    EXPECT_LT(level.position.x, 0.0f) << "On her left";
    EXPECT_LT(level.position.y, -0.2f) << "Under her chin";
    EXPECT_NEAR(glm::distance(level.position, down.position), 0.0f, 1e-5f);
    // Level, it meets her look some metres off; looking down, it follows, but not all the way.
    const glm::vec3 far = level.position + (level.rotation * forward * 6.0f);
    EXPECT_NEAR(far.x, 0.0f, 0.02f);
    EXPECT_NEAR(far.y, 0.0f, 0.02f);
    const float lowered = std::asin((down.rotation * forward).y);
    EXPECT_LT(lowered, -0.6f);
    EXPECT_GT(lowered, -1.0f);
}

// On a ladder her arms pass before it: it goes to the middle, and still meets her look.
TEST(Flashlight, OnALadderItIsClearOfHerArms) {
    const glm::quat level{1.0f, 0.0f, 0.0f, 0.0f};
    const game::BeamPlace place = game::ChestBeam(level, 0.0f, {0.0f, 0.0f}, {0.0f, 0.0f}, 1.0f);
    EXPECT_LT(std::abs(place.position.x), 0.05f);
    const glm::vec3 far = place.position + (place.rotation * glm::vec3(0.0f, 0.0f, -6.0f));
    EXPECT_NEAR(far.x, 0.0f, 0.02f);
    EXPECT_NEAR(far.y, 0.0f, 0.02f);
}

TEST(Flashlight, TheBatteryRunsDownDimsAndDies) {
    FlashlightState state;
    EXPECT_FLOAT_EQ(game::FlashlightBrightness(state, 1.0), 1.0f);
    game::DrainFlashlight(state, 90.0f, 100.0f);
    EXPECT_NEAR(state.battery, 0.1f, 1e-5f);
    float total = 0.0f;
    for (int step = 0; step < 100; ++step) {
        total += game::FlashlightBrightness(state, step * 0.05) / 100.0f;
    }
    EXPECT_LT(total, 0.9f) << "Low, it is dimmer";
    EXPECT_GT(total, 0.2f);
    game::DrainFlashlight(state, 50.0f, 100.0f);
    EXPECT_FLOAT_EQ(state.battery, 0.0f);
    EXPECT_FLOAT_EQ(game::FlashlightBrightness(state, 1.0), 0.0f);

    FlashlightState endless;
    game::DrainFlashlight(endless, 1000.0f, 0.0f);
    EXPECT_FLOAT_EQ(endless.battery, 1.0f) << "A lifetime of 0 never drains";
}

TEST(Flashlight, AFaultMakesItFailUntilItEnds) {
    FlashlightState state;
    state.fault = 2.0f;
    float lowest = 1.0f;
    for (int step = 0; step < 100; ++step) {
        lowest = std::min(lowest, game::FlashlightBrightness(state, step * 0.02));
    }
    EXPECT_LT(lowest, 0.1f);
    game::DrainFlashlight(state, 3.0f, 0.0f);
    EXPECT_FLOAT_EQ(state.fault, 0.0f);
    EXPECT_FLOAT_EQ(game::FlashlightBrightness(state, 0.5), 1.0f);
}

} // namespace
