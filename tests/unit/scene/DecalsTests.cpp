// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Decals.hpp>

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <optional>

using namespace daidalos;

namespace {

void ExpectNear(const glm::vec3& value, const glm::vec3& expected) {
    EXPECT_NEAR(glm::length(value - expected), 0.0f, 1e-5f) << value.x << " " << value.y << " " << value.z << " is not "
                                                            << expected.x << " " << expected.y << " " << expected.z;
}

// Three axes of length 1, each square to the others, turning the way X, Y and Z do.
void ExpectAFrame(const glm::mat3& frame) {
    for (int axis = 0; axis < 3; ++axis) {
        EXPECT_NEAR(glm::length(frame[axis]), 1.0f, 1e-5f);
    }
    ExpectNear(glm::cross(frame[0], frame[1]), frame[2]);
}

} // namespace

TEST(DecalFrame, ItsZIsOutOfTheSurfaceWhateverTheAngle) {
    for (const glm::vec3& normal :
         {glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 2.0f), glm::vec3(1.0f, 1.0f, 0.0f)}) {
        for (const float angle : {0.0f, 1.0f, 4.0f}) {
            const glm::mat3 frame = scene::DecalFrame(normal, std::nullopt, angle);
            ExpectAFrame(frame);
            ExpectNear(frame[2], glm::normalize(normal));
        }
    }
    // An angle turns the image about that Z.
    const glm::mat3 unturned = scene::DecalFrame({0.0f, 1.0f, 0.0f}, std::nullopt, 0.0f);
    const glm::mat3 turned = scene::DecalFrame({0.0f, 1.0f, 0.0f}, std::nullopt, 1.5707963f);
    EXPECT_NEAR(glm::dot(unturned[0], turned[0]), 0.0f, 1e-5f);
}

TEST(DecalFrame, AWayPutsTheImagesXAlongItOnTheSurface) {
    // A shot that goes north and down, onto a floor: what it throws lies to the north.
    const glm::mat3 floor = scene::DecalFrame({0.0f, 1.0f, 0.0f}, glm::vec3(0.0f, -1.0f, -1.0f), 2.0f);
    ExpectAFrame(floor);
    ExpectNear(floor[0], {0.0f, 0.0f, -1.0f});
    ExpectNear(floor[2], {0.0f, 1.0f, 0.0f});
    // The same shot onto a wall that faces south: it runs down the wall.
    const glm::mat3 wall = scene::DecalFrame({0.0f, 0.0f, 1.0f}, glm::vec3(0.0f, -1.0f, -1.0f), 2.0f);
    ExpectAFrame(wall);
    ExpectNear(wall[0], {0.0f, -1.0f, 0.0f});
}

TEST(DecalFrame, AWayStraightIntoTheSurfaceIsNoWay) {
    // The angle decides, as with none.
    const glm::mat3 into = scene::DecalFrame({0.0f, 0.0f, 1.0f}, glm::vec3(0.0f, 0.0f, -3.0f), 0.7f);
    const glm::mat3 none = scene::DecalFrame({0.0f, 0.0f, 1.0f}, std::nullopt, 0.7f);
    ExpectAFrame(into);
    ExpectNear(into[0], none[0]);
    // And a surface with no normal faces up.
    ExpectNear(scene::DecalFrame(glm::vec3(0.0f), std::nullopt, 0.0f)[2], {0.0f, 1.0f, 0.0f});
}

TEST(DecalGrowth, APoolSpreadsFastThenSlowlyToItsSize) {
    EXPECT_FLOAT_EQ(scene::DecalGrowth(0.0f, 8.0f, 0.2f), 0.2f);
    EXPECT_FLOAT_EQ(scene::DecalGrowth(8.0f, 8.0f, 0.2f), 1.0f);
    EXPECT_FLOAT_EQ(scene::DecalGrowth(20.0f, 8.0f, 0.2f), 1.0f);
    // Half its time gives three quarters of the way.
    EXPECT_FLOAT_EQ(scene::DecalGrowth(4.0f, 8.0f, 0.2f), 0.2f + (0.8f * 0.75f));
    float last = 0.0f;
    for (float age = 0.0f; age <= 8.0f; age += 0.5f) {
        const float size = scene::DecalGrowth(age, 8.0f, 0.2f);
        EXPECT_GE(size, last);
        last = size;
    }
}

TEST(DecalGrowth, AMarkThatDoesNotGrowIsWholeAtOnce) {
    EXPECT_FLOAT_EQ(scene::DecalGrowth(0.0f, 0.0f, 0.2f), 1.0f);
    EXPECT_FLOAT_EQ(scene::DecalGrowth(3.0f, 0.0f, 0.0f), 1.0f);
}

TEST(ClearOfMarks, OneMoreIsLeftOnlyAwayFromTheOthers) {
    const std::array<glm::vec3, 2> marks{glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f)};
    EXPECT_FALSE(scene::ClearOfMarks(marks, {0.05f, 0.0f, 0.0f}, 0.1f));
    EXPECT_FALSE(scene::ClearOfMarks(marks, {1.0f, 0.0f, 0.08f}, 0.1f));
    EXPECT_TRUE(scene::ClearOfMarks(marks, {0.5f, 0.0f, 0.0f}, 0.1f));
    // With no marks, anywhere; with no spacing, on top of one.
    EXPECT_TRUE(scene::ClearOfMarks({}, {0.0f, 0.0f, 0.0f}, 0.1f));
    EXPECT_TRUE(scene::ClearOfMarks(marks, {0.0f, 0.0f, 0.0f}, 0.0f));
}
