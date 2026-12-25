// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include "Grab.hpp"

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
        if (sandbox::Shake(struggle, side, kStep)) {
            break;
        }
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

TEST(GrabTest, OneSideHeldDoesNothing) {
    Struggle struggle;
    for (int step = 0; step < 600; ++step) {
        EXPECT_FALSE(sandbox::Shake(struggle, 1, kStep));
    }
    EXPECT_FLOAT_EQ(struggle.free, 0.0f);
    // Letting go between two pushes to the same side does not count them twice.
    static_cast<void>(sandbox::Shake(struggle, -1, kStep));
    const float once = struggle.free;
    static_cast<void>(sandbox::Shake(struggle, 0, kStep));
    static_cast<void>(sandbox::Shake(struggle, -1, kStep));
    EXPECT_LT(struggle.free, once);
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
