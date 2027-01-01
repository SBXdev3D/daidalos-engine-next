// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/HeavyThings.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

namespace {

// A bookcase that slides along +X, its front towards +Z.
game::HeavyThing Bookcase() {
    return {.from = {9.0f, 0.0f, -5.0f},
            .way = {1.0f, 0.0f, 0.0f},
            .slides = 1.3f,
            .low = {-0.7f, 0.0f, -0.23f},
            .high = {0.7f, 3.0f, 0.23f}};
}

constexpr glm::vec3 kBehind{7.6f, 0.0f, -4.9f};
constexpr glm::vec3 kItsWay{1.0f, -0.2f, 0.0f};

} // namespace

// Pushed from behind only, near enough, and facing the way it goes (ADR-0239).
TEST(HeavyThings, IsPushedFromBehindIt) {
    const game::HeavyThing bookcase = Bookcase();
    EXPECT_TRUE(game::CanPush(bookcase, kBehind, kItsWay));
    EXPECT_FALSE(game::CanPush(bookcase, kBehind, {-1.0f, 0.0f, 0.0f})) << "with their back to it";
    EXPECT_FALSE(game::CanPush(bookcase, {9.0f, 0.0f, -4.4f}, {0.0f, 0.0f, -1.0f})) << "from its front";
    EXPECT_FALSE(game::CanPush(bookcase, {10.4f, 0.0f, -5.0f}, {-1.0f, 0.0f, 0.0f})) << "back";
    EXPECT_FALSE(game::CanPush(bookcase, {6.0f, 0.0f, -5.0f}, kItsWay)) << "from too far";
    EXPECT_FALSE(game::CanPush(bookcase, {7.6f, 0.0f, -3.9f}, kItsWay)) << "past its side";
    EXPECT_FALSE(game::CanPush(bookcase, {7.6f, 3.6f, -5.0f}, kItsWay)) << "from the floor above";
}

TEST(HeavyThings, StaysOnceItIsThere) {
    game::HeavyThing bookcase = Bookcase();
    bookcase.moved = bookcase.slides;
    EXPECT_TRUE(bookcase.Done());
    EXPECT_FALSE(game::CanPush(bookcase, kBehind + glm::vec3(1.3f, 0.0f, 0.0f), kItsWay));
}

// Both palms are on its back, the left one to the left of who faces it, and go with it.
TEST(HeavyThings, HasRoomForBothPalms) {
    game::HeavyThing bookcase = Bookcase();
    for (const float aside : {-0.4f, 0.0f, 0.4f}) {
        const glm::vec3 feet = kBehind + glm::vec3(0.0f, 0.0f, aside);
        const auto [left, right] = game::PalmsOn(bookcase, feet);
        EXPECT_LT(left.z, right.z);
        for (const glm::vec3& palm : {left, right}) {
            EXPECT_NEAR(palm.x, 8.3f, 0.08f) << "on its back";
            EXPECT_LT(palm.x, 8.3f) << "not in it";
            EXPECT_GT(palm.z, -5.23f);
            EXPECT_LT(palm.z, -4.77f);
        }
        EXPECT_LT(game::StandsBehind(bookcase, feet).x, left.x - 0.3f);
    }
    const float before = game::PalmsOn(bookcase, kBehind)[0].x;
    bookcase.moved = 0.5f;
    EXPECT_FLOAT_EQ(game::PalmsOn(bookcase, kBehind)[0].x, before + 0.5f);
}

// It goes a step at a time, never back, and takes some seconds.
TEST(HeavyThings, GoesSlowly) {
    EXPECT_FLOAT_EQ(game::HeavySpeed(-0.1f), 0.0f);
    float gone = 0.0f;
    float seconds = 0.0f;
    for (; gone < 1.3f && seconds < 20.0f; seconds += 0.01f) {
        const float speed = game::HeavySpeed(seconds);
        ASSERT_GE(speed, 0.0f);
        ASSERT_LE(speed, game::kHeavyFastest);
        gone += speed * 0.01f;
    }
    EXPECT_GT(seconds, 4.0f);
    EXPECT_LT(seconds, 7.0f);
}
