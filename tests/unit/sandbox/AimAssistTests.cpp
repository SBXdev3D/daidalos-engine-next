// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>

#include "AimAssist.hpp"

namespace {

using sandbox::AimHelp;
using sandbox::AimTarget;
using sandbox::HelpAim;

constexpr glm::vec3 kEye{0.0f, 1.6f, 0.0f};
constexpr float kFrame = 1.0f / 60.0f;

// A target 6 m ahead, along -z, as yaw 0 looks, a little off to one side.
AimTarget Ahead(float sideways, float up = 0.0f) {
    return {.point = kEye + glm::vec3(sideways, up, -6.0f), .radius = 0.3f};
}

} // namespace

TEST(AimAssistTest, OverATargetTheStickTurnsSlowerTheNearerTheMiddle) {
    // ADR-0192: a little slower at its edge, slower still at its middle; away from it, not at all.
    const std::array middle{Ahead(0.0f)};
    const std::array edge{Ahead(0.5f)};
    const std::array away{Ahead(3.0f)};
    const AimHelp atMiddle = HelpAim(kEye, 0.0f, 0.0f, middle, 1.0f, 1.0f, kFrame);
    const AimHelp atEdge = HelpAim(kEye, 0.0f, 0.0f, edge, 1.0f, 1.0f, kFrame);
    EXPECT_LT(atMiddle.kept, atEdge.kept);
    EXPECT_LT(atEdge.kept, 1.0f);
    EXPECT_GE(atMiddle.kept, 0.3f);
    EXPECT_EQ(HelpAim(kEye, 0.0f, 0.0f, away, 1.0f, 1.0f, kFrame).kept, 1.0f);
    // Half the strength, half the help.
    const AimHelp half = HelpAim(kEye, 0.0f, 0.0f, middle, 1.0f, 0.5f, kFrame);
    EXPECT_NEAR(1.0f - half.kept, (1.0f - atMiddle.kept) * 0.5f, 1e-5f);
    EXPECT_EQ(HelpAim(kEye, 0.0f, 0.0f, middle, 1.0f, 0.0f, kFrame).kept, 1.0f);
}

TEST(AimAssistTest, TheViewIsPulledTowardATargetOnlyWhileTheSticksArePushed) {
    // To the right and above: turning right lowers the yaw, looking up raises the pitch.
    const std::array target{Ahead(0.3f, 0.2f)};
    const AimHelp moving = HelpAim(kEye, 0.0f, 0.0f, target, 1.0f, 1.0f, kFrame);
    EXPECT_LT(moving.yaw, 0.0f);
    EXPECT_GT(moving.pitch, 0.0f);
    // Nobody moves the view: it stays.
    const AimHelp still = HelpAim(kEye, 0.0f, 0.0f, target, 0.0f, 1.0f, kFrame);
    EXPECT_EQ(still.yaw, 0.0f);
    EXPECT_EQ(still.pitch, 0.0f);
    // Pulled for long enough, the look ends on the target, and goes no further.
    float yaw = 0.0f;
    float pitch = 0.0f;
    for (int frame = 0; frame < 600; ++frame) {
        const AimHelp help = HelpAim(kEye, yaw, pitch, target, 1.0f, 1.0f, kFrame);
        yaw += help.yaw;
        pitch += help.pitch;
    }
    const glm::vec3 toward = glm::normalize(target[0].point - kEye);
    EXPECT_NEAR(yaw, std::atan2(-toward.x, -toward.z), 1e-3f);
    EXPECT_NEAR(pitch, std::asin(toward.y), 1e-3f);
}

TEST(AimAssistTest, TheTargetNearestTheMiddleIsTheOneHelpedOnto) {
    // One on each side, the right one nearer the middle: the pull goes right.
    const std::array targets{Ahead(-0.5f), Ahead(0.2f)};
    EXPECT_LT(HelpAim(kEye, 0.0f, 0.0f, targets, 1.0f, 1.0f, kFrame).yaw, 0.0f);
    // Behind the eye, or too far off, none.
    const std::array behind{AimTarget{.point = kEye + glm::vec3(0.0f, 0.0f, 6.0f), .radius = 0.3f}};
    EXPECT_EQ(HelpAim(kEye, 0.0f, 0.0f, behind, 1.0f, 1.0f, kFrame).kept, 1.0f);
    const std::array far{AimTarget{.point = kEye + glm::vec3(0.0f, 0.0f, -40.0f), .radius = 0.3f}};
    EXPECT_EQ(HelpAim(kEye, 0.0f, 0.0f, far, 1.0f, 1.0f, kFrame).kept, 1.0f);
    EXPECT_EQ(HelpAim(kEye, 0.0f, 0.0f, std::span<const AimTarget>(), 1.0f, 1.0f, kFrame).kept, 1.0f);
}
