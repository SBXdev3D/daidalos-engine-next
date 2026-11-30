// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <cmath>

#include "ThirdPerson.hpp"

TEST(ThirdPersonTest, TheArmPutsTheCameraBehindAndRightOfTheHead) {
    // Looking north (-Z) level: the camera is south of the head and to its east.
    const manor::ArmPose pose = manor::PlaceArm({0.0f, 1.5f, 0.0f}, 0.0f, 0.0f, 2.0f, 0.5f, 100.0f, 0.25f);
    EXPECT_NEAR(pose.camera.x, 0.5f, 1e-4f);
    EXPECT_NEAR(pose.camera.y, 1.5f, 1e-4f);
    EXPECT_NEAR(pose.camera.z, 2.0f, 1e-4f);
    // Looking down, the camera rises behind.
    EXPECT_GT(manor::PlaceArm({0.0f, 1.5f, 0.0f}, 0.0f, glm::radians(-30.0f), 2.0f, 0.5f, 100.0f, 0.25f).camera.y,
              2.4f);
}

TEST(ThirdPersonTest, AWallPullsTheCameraInFrontOfIt) {
    const manor::ArmPose pose = manor::PlaceArm({0.0f, 1.5f, 0.0f}, 0.0f, 0.0f, 2.0f, 0.5f, 1.0f, 0.25f);
    EXPECT_NEAR(glm::distance(pose.camera, pose.pivot), 0.75f, 1e-4f);
}

TEST(ThirdPersonTest, TheBodyTurnsTheShortWayAndNoFasterThanItsStep) {
    // From just left of south to just right of it: through south, not round the north.
    const float from = glm::pi<float>() - 0.1f;
    const float to = -glm::pi<float>() + 0.1f;
    const float turned = manor::TurnTowards(from, to, 0.05f);
    EXPECT_NEAR(std::remainder(turned - from, glm::two_pi<float>()), 0.05f, 1e-4f);
    EXPECT_NEAR(manor::TurnTowards(0.0f, 0.3f, 1.0f), 0.3f, 1e-5f);
}

TEST(ThirdPersonTest, TheReticleClosesAsTheAimSteadies) {
    EXPECT_FLOAT_EQ(manor::ReticleOpening(0.0f), 1.0f);
    EXPECT_FLOAT_EQ(manor::ReticleOpening(1.0f), 0.0f);
    EXPECT_GT(manor::ReticleOpening(0.3f), manor::ReticleOpening(0.6f));
}
