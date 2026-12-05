// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "Factory.hpp"

namespace {

constexpr float kStep = 1.0f / 60.0f;

sandbox::Movement Heavy() {
    return {.walkSpeed = 1.5f, .runFactor = 2.9f, .acceleration = 12.0f, .braking = 18.0f, .airControl = 0.25f};
}

} // namespace

TEST(MovementTest, TheFactorysBodyIsAtItsSpeedAtOnce) {
    const sandbox::Movement movement;
    const glm::vec3 wanted{3.5f, 0.0f, 0.0f};
    EXPECT_EQ(sandbox::WalkVelocity(glm::vec3(0.0f), wanted, movement, true, kStep), wanted);
    EXPECT_EQ(sandbox::WalkVelocity(wanted, glm::vec3(0.0f), movement, false, kStep), glm::vec3(0.0f));
}

TEST(MovementTest, ABodyWithWeightGainsItsSpeedAndLosesItFaster) {
    const sandbox::Movement movement = Heavy();
    const glm::vec3 wanted{0.0f, 0.0f, -4.0f};
    glm::vec3 velocity{0.0f};
    int gaining = 0;
    while (velocity != wanted && gaining < 600) {
        const glm::vec3 next = sandbox::WalkVelocity(velocity, wanted, movement, true, kStep);
        EXPECT_LE(glm::distance(next, velocity), (movement.acceleration * kStep) + 1e-5f);
        velocity = next;
        ++gaining;
    }
    // Four meters a second at twelve a second each second: a third of a second.
    EXPECT_NEAR(static_cast<float>(gaining) * kStep, 4.0f / 12.0f, 2.0f * kStep);
    int losing = 0;
    while (velocity != glm::vec3(0.0f) && losing < 600) {
        velocity = sandbox::WalkVelocity(velocity, glm::vec3(0.0f), movement, true, kStep);
        ++losing;
    }
    EXPECT_LT(losing, gaining);
    EXPECT_NEAR(static_cast<float>(losing) * kStep, 4.0f / 18.0f, 2.0f * kStep);
}

TEST(MovementTest, InTheAirTheBodyKeepsMostOfItsWay) {
    const sandbox::Movement movement = Heavy();
    const glm::vec3 going{0.0f, 0.0f, -4.0f};
    const glm::vec3 ground = sandbox::WalkVelocity(going, -going, movement, true, kStep);
    const glm::vec3 air = sandbox::WalkVelocity(going, -going, movement, false, kStep);
    EXPECT_NEAR(glm::distance(air, going), glm::distance(ground, going) * movement.airControl, 1e-5f);
}

TEST(MovementTest, ATurnKeepsTheSpeedWithinWhatWasAsked) {
    const sandbox::Movement movement = Heavy();
    glm::vec3 velocity{4.0f, 0.0f, 0.0f};
    for (int step = 0; step < 120; ++step) {
        velocity = sandbox::WalkVelocity(velocity, {0.0f, 0.0f, -4.0f}, movement, true, kStep);
        EXPECT_LE(glm::length(velocity), 4.0f + 1e-4f);
    }
    EXPECT_EQ(velocity, glm::vec3(0.0f, 0.0f, -4.0f));
}

TEST(MovementTest, ARunThatGoesForwardIsAWalkSidewaysAndBackwards) {
    sandbox::Movement movement = Heavy();
    const glm::vec3 facing{0.0f, 0.0f, -1.0f};
    // The factory runs every way.
    EXPECT_FLOAT_EQ(sandbox::RunShare({1.0f, 0.0f, 0.0f}, facing, movement), 1.0f);
    movement.runsForward = true;
    EXPECT_FLOAT_EQ(sandbox::RunShare(facing, facing, movement), 1.0f);
    EXPECT_FLOAT_EQ(sandbox::RunShare({0.5f, 0.0f, -0.5f}, facing, movement), 1.0f);
    EXPECT_FLOAT_EQ(sandbox::RunShare({1.0f, 0.0f, 0.0f}, facing, movement), 0.0f);
    EXPECT_FLOAT_EQ(sandbox::RunShare(-facing, facing, movement), 0.0f);
    const float slanted = sandbox::RunShare({1.0f, 0.0f, -0.5f}, facing, movement);
    EXPECT_GT(slanted, 0.0f);
    EXPECT_LT(slanted, 1.0f);
    // Going nowhere runs nowhere.
    EXPECT_FLOAT_EQ(sandbox::RunShare(glm::vec3(0.0f), facing, movement), 0.0f);
}

TEST(MovementTest, TheEyesSettleIntoAStanceWithoutACut) {
    for (const float frame : {1.0f / 144.0f, 1.0f / 60.0f, 1.0f / 30.0f, 0.1f}) {
        float height = 1.5f;
        float velocity = 0.0f;
        float lowest = height;
        float fastest = 0.0f;
        float first = 0.0f;
        for (float time = 0.0f; time < 2.0f; time += frame) {
            const float before = height;
            sandbox::SettleEyes(height, velocity, 0.75f, 2.3f, frame);
            if (time == 0.0f) {
                first = (before - height) / frame;
            }
            fastest = std::max(fastest, (before - height) / frame);
            lowest = std::min(lowest, height);
        }
        // Down in a third of a second, gently at first, a little past the stance, and back to it.
        EXPECT_NEAR(height, 0.75f, 0.002f) << frame;
        EXPECT_NEAR(velocity, 0.0f, 0.02f) << frame;
        EXPECT_LT(lowest, 0.75f - 0.004f) << frame;
        EXPECT_GT(lowest, 0.75f - 0.06f) << frame;
        EXPECT_LT(fastest, 6.0f) << frame;
        // (A frame of a tenth of a second is most of the way: there is no start to see.)
        if (frame < 0.05f) {
            EXPECT_LT(first, fastest) << frame;
        }
    }
    // Already there, it stays.
    float height = 0.75f;
    float velocity = 0.0f;
    sandbox::SettleEyes(height, velocity, 0.75f, 2.3f, 1.0f / 60.0f);
    EXPECT_FLOAT_EQ(height, 0.75f);
}

TEST(MovementTest, TheRunButtonRunsHeldToggledOrAlways) {
    // ADR-0192: input.run's three ways, and anything else as the first.
    using sandbox::RunMode;
    EXPECT_EQ(sandbox::RunModeOf("hold"), RunMode::Hold);
    EXPECT_EQ(sandbox::RunModeOf("toggle"), RunMode::Toggle);
    EXPECT_EQ(sandbox::RunModeOf("always"), RunMode::Always);
    EXPECT_EQ(sandbox::RunModeOf("sometimes"), RunMode::Hold);
    // Held: while the button is.
    EXPECT_TRUE(sandbox::Runs(RunMode::Hold, true, false));
    EXPECT_FALSE(sandbox::Runs(RunMode::Hold, false, true));
    // Toggled: while the run it switched on is, whatever the button does now.
    EXPECT_TRUE(sandbox::Runs(RunMode::Toggle, false, true));
    EXPECT_FALSE(sandbox::Runs(RunMode::Toggle, true, false));
    // Always: but while the button is held, which walks.
    EXPECT_TRUE(sandbox::Runs(RunMode::Always, false, false));
    EXPECT_FALSE(sandbox::Runs(RunMode::Always, true, false));
}

TEST(MovementTest, TheBreathComesAfterFourSecondsOfRunningAndGoesWithRest) {
    // ADR-0192: winded only once the player has run for 4 s, fully 1.5 s later; rest gives it back over 6 s.
    sandbox::Player player;
    const auto pass = [&player](bool running, int tenths) {
        player.running = running;
        for (int tenth = 0; tenth < tenths; ++tenth) {
            sandbox::Wind(player, 0.1f);
        }
    };
    pass(true, 39);
    EXPECT_FLOAT_EQ(player.winded, 0.0f);
    pass(true, 17);
    EXPECT_FLOAT_EQ(player.winded, 1.0f);
    pass(false, 30);
    EXPECT_NEAR(player.winded, 0.5f, 1e-3f);
    // Running again after the rest, the breath holds until the run has made up what the rest gave back.
    pass(true, 1);
    EXPECT_NEAR(player.winded, 0.5f, 1e-3f);
    pass(false, 40);
    EXPECT_FLOAT_EQ(player.winded, 0.0f);
    EXPECT_FLOAT_EQ(player.runTime, 0.0f);
    // A dead player gets no more winded.
    player.dead = true;
    pass(true, 60);
    EXPECT_FLOAT_EQ(player.winded, 0.0f);
}
