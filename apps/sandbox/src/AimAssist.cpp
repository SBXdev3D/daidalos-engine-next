// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "AimAssist.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {

// Meters beyond a target's body within which the aim is helped, as seen at its distance.
constexpr float kAimSlack = 0.35f;
// The narrowest and the widest the help reaches, around a target.
constexpr float kNarrowest = glm::radians(1.5f);
constexpr float kWidest = glm::radians(8.0f);
// At full strength, over the middle of a target: the share of the stick's turn taken away, and radians a second the
// view is pulled while the sticks are pushed all the way.
constexpr float kFriction = 0.6f;
constexpr float kPull = 0.35f;

} // namespace

AimHelp HelpAim(const glm::vec3& eye, float yaw, float pitch, std::span<const AimTarget> targets, float activity,
                float strength, float delta) {
    AimHelp help;
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (strength <= 0.0f) {
        return help;
    }
    // The target nearest the middle of the view, for its reach: how far off it is, in yaw and pitch, and how near.
    float bestYaw = 0.0f;
    float bestPitch = 0.0f;
    float closeness = 0.0f;
    for (const AimTarget& target : targets) {
        const glm::vec3 toward = target.point - eye;
        const float distance = glm::length(toward);
        if (distance < 0.1f || distance > kAimAssistRange) {
            continue;
        }
        const float level = std::sqrt((toward.x * toward.x) + (toward.z * toward.z));
        const float offYaw = std::remainder(std::atan2(-toward.x, -toward.z) - yaw, glm::two_pi<float>());
        const float offPitch = std::atan2(toward.y, level) - pitch;
        // Sideways, an angle of yaw is narrower the higher the look.
        const float off = std::hypot(offYaw * std::cos(pitch), offPitch);
        const float reach = std::clamp(std::atan((target.radius + kAimSlack) / distance), kNarrowest, kWidest);
        const float near = 1.0f - (off / reach);
        if (near > closeness) {
            closeness = near;
            bestYaw = offYaw;
            bestPitch = offPitch;
        }
    }
    if (closeness <= 0.0f) {
        return help;
    }
    help.kept = 1.0f - (kFriction * strength * closeness);
    // Toward it, never past it.
    const float off = std::hypot(bestYaw, bestPitch);
    const float pull = std::min(kPull * strength * std::clamp(activity, 0.0f, 1.0f) * closeness * delta, off);
    if (off > 0.0f) {
        help.yaw = bestYaw / off * pull;
        help.pitch = bestPitch / off * pull;
    }
    return help;
}

} // namespace sandbox
