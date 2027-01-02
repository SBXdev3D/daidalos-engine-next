// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include "Grab.hpp"

using sandbox::Shaken;
using sandbox::Struggle;

namespace {

constexpr float kStep = 1.0f / 60.0f;

/// The seconds to shake free by pushing to the other side so many times a second, or 10 for never.
float ShakenBy(float pushesASecond) {
    Struggle struggle;
    float time = 0.0f;
    while (time < 10.0f) {
        const int side = static_cast<int>(time * pushesASecond) % 2 == 0 ? -1 : 1;
        time += kStep;
        static_cast<void>(sandbox::Shake(struggle, side, false, kStep));
        if (struggle.free >= 1.0f) {
            break;
        }
    }
    return time;
}

/// The same by any other button, pressed so many times a second.
float PressedBy(float pressesASecond) {
    Struggle struggle;
    float time = 0.0f;
    int presses = 0;
    while (time < 10.0f && struggle.free < 1.0f) {
        time += kStep;
        const bool pressed = static_cast<int>(time * pressesASecond) > presses;
        presses += pressed ? 1 : 0;
        static_cast<void>(sandbox::Shake(struggle, 0, pressed, kStep));
    }
    return time;
}

} // namespace

TEST(GrabTest, PushingLeftAndRightInTurnShakesItOff) {
    // Fast, she is free after one bite at most; at ease, before it lets go by itself.
    EXPECT_LT(ShakenBy(8.0f), sandbox::kFirstBite + sandbox::kNextBite);
    EXPECT_LT(ShakenBy(5.0f), sandbox::kFirstBite + (2.0f * sandbox::kNextBite));
    EXPECT_GT(ShakenBy(5.0f), sandbox::kFirstBite);
    // Slowly, never: what she won is lost between two pushes.
    EXPECT_GE(ShakenBy(1.0f), 10.0f);
}

TEST(GrabTest, OneSideHeldIsOnePush) {
    Struggle struggle;
    EXPECT_EQ(sandbox::Shake(struggle, 1, false, kStep), Shaken::Push);
    for (int step = 0; step < 600; ++step) {
        EXPECT_EQ(sandbox::Shake(struggle, 1, false, kStep), Shaken::Nothing);
    }
    EXPECT_FLOAT_EQ(struggle.free, 0.0f);
}

TEST(GrabTest, APushAgainstItThrowsHerToTheOtherSide) {
    Struggle struggle{.thrown = -1};
    EXPECT_EQ(sandbox::Shake(struggle, 1, false, kStep), Shaken::Push);
    EXPECT_EQ(struggle.thrown, 1);
    const float against = struggle.free;
    // Let go and pushed the way she is thrown: it helps less, and she stays there.
    static_cast<void>(sandbox::Shake(struggle, 0, false, kStep));
    const float before = struggle.free;
    EXPECT_EQ(sandbox::Shake(struggle, 1, false, kStep), Shaken::Press);
    EXPECT_EQ(struggle.thrown, 1);
    EXPECT_GT(struggle.free, before);
    EXPECT_LT(struggle.free - before, against);
}

TEST(GrabTest, AnyButtonPressedFastHelpsALittleLess) {
    EXPECT_LT(PressedBy(7.0f), sandbox::kFirstBite + (2.0f * sandbox::kNextBite));
    EXPECT_GT(PressedBy(7.0f), ShakenBy(7.0f));
    EXPECT_GE(PressedBy(1.0f), 10.0f);
}

TEST(GrabTest, OnlyWhoDoesNothingIsToldHowAndNeverAgain) {
    Struggle struggle;
    static_cast<void>(sandbox::Shake(struggle, 0, false, sandbox::kTellsAfter - 0.1f));
    EXPECT_FALSE(sandbox::TellsHow(struggle, false));
    static_cast<void>(sandbox::Shake(struggle, 0, false, 0.2f));
    EXPECT_TRUE(sandbox::TellsHow(struggle, false));
    EXPECT_FALSE(sandbox::TellsHow(struggle, true));
    static_cast<void>(sandbox::Shake(struggle, 0, true, kStep));
    EXPECT_FALSE(sandbox::TellsHow(struggle, false));
}

TEST(GrabTest, HoldingAButtonDoesAsWellAsPushingAtEase) {
    Struggle struggle;
    float time = 0.0f;
    while (time < 10.0f && !sandbox::ShakeByHolding(struggle, true, kStep)) {
        time += kStep;
    }
    EXPECT_GT(time, ShakenBy(8.0f));
    EXPECT_LT(time, sandbox::kFirstBite + (2.0f * sandbox::kNextBite));
    // Let go, it is lost.
    EXPECT_FALSE(sandbox::ShakeByHolding(struggle, false, 1.0f));
    EXPECT_LT(struggle.free, 1.0f);
}

TEST(GrabTest, ItBitesAtItsTimes) {
    EXPECT_EQ(sandbox::BitesBetween(0.0f, sandbox::kFirstBite - 0.01f), 0);
    EXPECT_EQ(sandbox::BitesBetween(sandbox::kFirstBite - 0.01f, sandbox::kFirstBite + 0.01f), 1);
    EXPECT_EQ(sandbox::BitesBetween(sandbox::kFirstBite + 0.01f, sandbox::kFirstBite + sandbox::kNextBite - 0.01f), 0);
    // One long step misses none.
    EXPECT_EQ(sandbox::BitesBetween(0.0f, sandbox::kFirstBite + (2.0f * sandbox::kNextBite) + 0.01f), 3);
    // What frees her at once does so before it bites.
    EXPECT_LT(sandbox::kDefends, sandbox::kFirstBite);
}

// From under a ladder it reaches an ankle before it, neither at its own feet nor over its head (ADR-0243).
TEST(GrabTest, AnAnkleIsReachedOverItsFeetAndBeforeIt) {
    const glm::vec3 feet{1.0f, 0.5f, 2.0f};
    const glm::vec3 before = feet + glm::vec3(0.0f, 1.0f, -0.6f);
    EXPECT_TRUE(sandbox::ReachesAnkle(before, feet, 0.0f));
    EXPECT_FALSE(sandbox::ReachesAnkle(before, feet, 3.1f)) << "behind it";
    EXPECT_FALSE(sandbox::ReachesAnkle(feet + glm::vec3(0.0f, 0.1f, -0.6f), feet, 0.0f)) << "she stands";
    EXPECT_FALSE(sandbox::ReachesAnkle(feet + glm::vec3(0.0f, 2.1f, -0.6f), feet, 0.0f)) << "she is too high";
    EXPECT_FALSE(sandbox::ReachesAnkle(feet + glm::vec3(0.0f, 1.0f, -1.5f), feet, 0.0f)) << "it is too far";
    EXPECT_TRUE(sandbox::ReachesAnkle(feet + glm::vec3(0.0f, 1.0f, 0.1f), feet, 0.0f)) << "right over it";
}

TEST(GrabTest, AnAnkleHeldIsPulledAndKicks) {
    const glm::vec3 down{0.0f, -1.0f, 0.0f};
    sandbox::Grab grab;
    EXPECT_FLOAT_EQ(sandbox::AnklePulled(grab, down).y, 0.0f) << "just caught";
    grab.held = 1.0f;
    const float pulled = sandbox::AnklePulled(grab, down).y;
    EXPECT_LT(pulled, -0.03f);
    grab.forced = 1.0f;
    EXPECT_GT(sandbox::AnklePulled(grab, down).y, pulled + 0.05f) << "a push kicks it up";
    EXPECT_FLOAT_EQ(sandbox::AnklePulled(grab, glm::vec3(0.0f)).y, 0.0f);
}
