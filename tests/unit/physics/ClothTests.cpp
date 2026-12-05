// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/physics/Cloth.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

using namespace daidalos;
using physics::Cloth;
using physics::ClothDesc;

namespace {

constexpr float kStep = 1.0f / 60.0f;

// A cloth left to hang for so many seconds, in what the step gives.
void Hang(Cloth& cloth, float seconds, physics::ClothStep step = {}) {
    step.seconds = kStep;
    for (float time = 0.0f; time < seconds; time += kStep) {
        cloth.Step(step);
    }
}

// How much longer than in the cloth laid flat the most stretched pair of neighbours is: 0.05 is 5 %.
float Stretch(const Cloth& cloth) {
    const ClothDesc& desc = cloth.Desc();
    const std::span<const glm::vec3> points = cloth.Points();
    const float across = desc.width / static_cast<float>(desc.columns - 1);
    const float down = desc.height / static_cast<float>(desc.rows - 1);
    float most = 0.0f;
    for (std::uint32_t row = 0; row < desc.rows; ++row) {
        for (std::uint32_t column = 0; column < desc.columns; ++column) {
            if (column + 1 < desc.columns) {
                most = std::max(most,
                                glm::distance(points[cloth.Index(column, row)], points[cloth.Index(column + 1, row)]) /
                                        across -
                                    1.0f);
            }
            if (row + 1 < desc.rows) {
                most = std::max(
                    most, glm::distance(points[cloth.Index(column, row)], points[cloth.Index(column, row + 1)]) / down -
                              1.0f);
            }
        }
    }
    return most;
}

bool Finite(const Cloth& cloth) {
    return std::ranges::all_of(cloth.Points(), [](const glm::vec3& point) {
        return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
    });
}

// The middle of the bottom edge.
glm::vec3 Hem(const Cloth& cloth) {
    return cloth.Points()[cloth.Index(cloth.Desc().columns / 2, cloth.Desc().rows - 1)];
}

} // namespace

TEST(ClothFlat, ItsTopEdgeIsAlongXAndItHangsDown) {
    const ClothDesc desc{.width = 2.0f, .height = 3.0f, .columns = 5, .rows = 4};
    EXPECT_EQ(physics::ClothFlat(desc, 0, 0), glm::vec3(-1.0f, 0.0f, 0.0f));
    EXPECT_EQ(physics::ClothFlat(desc, 4, 0), glm::vec3(1.0f, 0.0f, 0.0f));
    EXPECT_EQ(physics::ClothFlat(desc, 2, 3), glm::vec3(0.0f, -3.0f, 0.0f));
    EXPECT_EQ(physics::ClothFlat(desc, 1, 1), glm::vec3(-0.5f, -1.0f, 0.0f));
}

TEST(Cloth, AFlatOneHangsStillWhereItWasMade) {
    Cloth cloth({.width = 1.2f, .height = 2.0f, .columns = 9, .rows = 13, .gather = 1.0f}, glm::mat4(1.0f));
    Hang(cloth, 3.0f);
    ASSERT_TRUE(Finite(cloth));
    // Its top edge where it was hung, the rest under it, no longer than it is.
    EXPECT_NEAR(glm::distance(cloth.Points()[0], glm::vec3(-0.6f, 0.0f, 0.0f)), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::distance(Hem(cloth), glm::vec3(0.0f, -2.0f, 0.0f)), 0.0f, 0.03f);
    EXPECT_LT(Stretch(cloth), 0.03f);
    EXPECT_LT(cloth.Speed(), 0.05f);
    // Its face looks along +Z, as its frame does.
    const glm::mat3 frame = cloth.Frame(4, 6);
    EXPECT_NEAR(glm::distance(frame[0], glm::vec3(1.0f, 0.0f, 0.0f)), 0.0f, 0.02f);
    EXPECT_NEAR(glm::distance(frame[1], glm::vec3(0.0f, 1.0f, 0.0f)), 0.0f, 0.02f);
    EXPECT_NEAR(glm::distance(frame[2], glm::vec3(0.0f, 0.0f, 1.0f)), 0.0f, 0.02f);
}

TEST(Cloth, AGatheredOneHangsInFoldsOverLessThanItsWidth) {
    Cloth cloth({.width = 2.0f, .height = 2.4f, .columns = 17, .rows = 21, .gather = 0.6f, .folds = 4},
                glm::mat4(1.0f));
    Hang(cloth, 4.0f);
    ASSERT_TRUE(Finite(cloth));
    // Hung over 1.2 m of rail, its two ends that far apart.
    const std::span<const glm::vec3> points = cloth.Points();
    EXPECT_NEAR(points[16].x - points[0].x, 1.2f, 1e-3f);
    // The cloth is all there: the top edge, measured along its folds, is as long as the cloth is wide.
    float along = 0.0f;
    for (std::uint32_t column = 1; column < 17; ++column) {
        along += glm::distance(points[column - 1], points[column]);
    }
    EXPECT_NEAR(along, 2.0f, 0.02f);
    // And it is still in folds half way down: some of it in front of the rail, some behind.
    float front = 0.0f;
    float back = 0.0f;
    for (std::uint32_t column = 0; column < 17; ++column) {
        front = std::max(front, points[cloth.Index(column, 10)].z);
        back = std::min(back, points[cloth.Index(column, 10)].z);
    }
    EXPECT_GT(front, 0.03f);
    EXPECT_LT(back, -0.03f);
    EXPECT_LT(Stretch(cloth), 0.05f);
    EXPECT_LT(cloth.Speed(), 0.1f);
}

TEST(Cloth, TheAirPushesItDownwindAndALightOneFurther) {
    const std::array<glm::vec3, 1> wind{glm::vec3(0.0f, 0.0f, 2.0f)};
    Cloth velvet({.width = 1.2f, .height = 2.0f, .columns = 9, .rows = 13, .gather = 1.0f, .weight = 0.4f},
                 glm::mat4(1.0f));
    Cloth net({.width = 1.2f, .height = 2.0f, .columns = 9, .rows = 13, .gather = 1.0f, .weight = 0.08f},
              glm::mat4(1.0f));
    Hang(velvet, 5.0f, {.air = wind});
    Hang(net, 5.0f, {.air = wind});
    ASSERT_TRUE(Finite(velvet));
    ASSERT_TRUE(Finite(net));
    EXPECT_GT(Hem(velvet).z, 0.15f);
    EXPECT_GT(Hem(net).z, Hem(velvet).z + 0.2f);
    // It is lifted, not stretched: its hem is higher than when it hangs.
    EXPECT_GT(Hem(net).y, -1.95f);
    EXPECT_LT(Stretch(net), 0.05f);
    // Its top edge has not moved.
    EXPECT_NEAR(glm::distance(net.Points()[4], glm::vec3(0.0f, 0.0f, 0.0f)), 0.0f, 1e-4f);
}

TEST(Cloth, StillAirBringsItToRest) {
    const std::array<glm::vec3, 1> wind{glm::vec3(0.0f, 0.0f, 3.0f)};
    Cloth cloth({.width = 1.2f, .height = 2.0f, .columns = 9, .rows = 13, .gather = 1.0f}, glm::mat4(1.0f));
    Hang(cloth, 2.0f, {.air = wind});
    EXPECT_GT(Hem(cloth).z, 0.2f);
    Hang(cloth, 12.0f);
    EXPECT_LT(std::abs(Hem(cloth).z), 0.05f);
    EXPECT_LT(cloth.Speed(), 0.1f);
}

TEST(Cloth, ItStaysOutOfACapsuleAndOnItsSideOfAPlane) {
    Cloth cloth({.width = 1.2f, .height = 2.0f, .columns = 13, .rows = 21, .gather = 1.0f}, glm::mat4(1.0f));
    // A body that stands against it, its back a hand through where the cloth hung.
    const std::array<physics::ClothCapsule, 1> body{
        physics::ClothCapsule{.from = {0.0f, -2.0f, 0.25f}, .to = {0.0f, -0.6f, 0.25f}, .radius = 0.3f}};
    // And a wall 20 cm behind it.
    const std::array<physics::ClothPlane, 1> wall{physics::ClothPlane{.normal = {0.0f, 0.0f, 1.0f}, .distance = -0.2f}};
    Hang(cloth, 3.0f, {.capsules = body, .planes = wall});
    ASSERT_TRUE(Finite(cloth));
    for (const glm::vec3& point : cloth.Points()) {
        const glm::vec3 nearest(0.0f, std::clamp(point.y, -2.0f, -0.6f), 0.25f);
        EXPECT_GT(glm::distance(point, nearest), 0.3f);
        EXPECT_GT(point.z, -0.2f);
    }
    EXPECT_LT(Stretch(cloth), 0.08f);
}

TEST(Cloth, ItFollowsItsRailAndIsHungAgainWhenTheRailJumps) {
    Cloth cloth({.width = 1.0f, .height = 1.5f, .columns = 9, .rows = 13, .gather = 1.0f}, glm::mat4(1.0f));
    // A rail that slides a meter in a second: the cloth goes with it.
    glm::mat4 world(1.0f);
    for (int step = 0; step < 60; ++step) {
        world = glm::translate(glm::mat4(1.0f), glm::vec3(static_cast<float>(step + 1) / 60.0f, 0.0f, 0.0f));
        cloth.Step({.seconds = kStep, .world = world});
    }
    Hang(cloth, 3.0f, {.world = world});
    ASSERT_TRUE(Finite(cloth));
    EXPECT_NEAR(cloth.Points()[4].x, 1.0f, 1e-3f);
    EXPECT_NEAR(Hem(cloth).x, 1.0f, 0.05f);
    // A rail that is suddenly ten meters away: hung there at once, at rest.
    world = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 2.0f, 0.0f));
    cloth.Step({.seconds = kStep, .world = world});
    EXPECT_NEAR(glm::distance(Hem(cloth), glm::vec3(10.0f, 0.5f, 0.0f)), 0.0f, 0.02f);
    EXPECT_LT(Stretch(cloth), 0.02f);
}

TEST(Cloth, AGaleALongFrameAndNoTimeAtAllDoNotBreakIt) {
    const std::array<glm::vec3, 1> gale{glm::vec3(30.0f, 10.0f, 40.0f)};
    Cloth cloth({.width = 1.6f, .height = 2.4f, .columns = 15, .rows = 21, .gather = 0.7f, .weight = 0.05f},
                glm::mat4(1.0f));
    for (int step = 0; step < 300; ++step) {
        // Frames of every length, a second among them.
        cloth.Step({.seconds = step % 50 == 0 ? 1.0f : 0.004f * static_cast<float>(1 + (step % 9)), .air = gale});
    }
    cloth.Step({.seconds = 0.0f, .air = gale});
    ASSERT_TRUE(Finite(cloth));
    EXPECT_LT(Stretch(cloth), 0.25f);
    // Its box is around it.
    for (const glm::vec3& point : cloth.Points()) {
        EXPECT_TRUE(glm::all(glm::greaterThanEqual(point, cloth.Lowest())));
        EXPECT_TRUE(glm::all(glm::lessThanEqual(point, cloth.Highest())));
    }
}

TEST(Cloth, ALongerStepIsTakenInMoreStepsWithinIt) {
    // ADR-0187: four for a frame at 60 a second or at 30, and none longer than 1/120 s: six for the longest step,
    // which a longer frame is cut to.
    EXPECT_EQ(physics::ClothSubsteps(1.0f / 60.0f), 4);
    EXPECT_EQ(physics::ClothSubsteps(1.0f / 30.0f), 4);
    EXPECT_EQ(physics::ClothSubsteps(1.0f / 24.0f), 5);
    EXPECT_EQ(physics::ClothSubsteps(1.0f / 20.0f), 6);
    EXPECT_EQ(physics::ClothSubsteps(1.0f), 6);
    EXPECT_EQ(physics::ClothSubsteps(0.0f), 4);
}

TEST(Cloth, WhatItIsMadeAsIsKeptWithinWhatItCanBe) {
    const Cloth cloth({.width = -1.0f,
                       .height = 0.0f,
                       .columns = 1,
                       .rows = 500,
                       .gather = 0.0f,
                       .folds = 99,
                       .weight = 0.0f,
                       .limp = 4.0f},
                      glm::mat4(1.0f));
    EXPECT_EQ(cloth.Desc().columns, 2U);
    EXPECT_EQ(cloth.Desc().rows, 64U);
    EXPECT_GT(cloth.Desc().width, 0.0f);
    EXPECT_GT(cloth.Desc().height, 0.0f);
    EXPECT_FLOAT_EQ(cloth.Desc().gather, 0.3f);
    EXPECT_GT(cloth.Desc().weight, 0.0f);
    EXPECT_FLOAT_EQ(cloth.Desc().limp, 1.0f);
    EXPECT_EQ(cloth.Points().size(), 128U);
    EXPECT_TRUE(Finite(cloth));
}
