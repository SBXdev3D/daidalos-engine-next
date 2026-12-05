// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/vec3.hpp>

#include <span>

namespace sandbox {

/// What a gamepad's aim is helped onto (ADR-0192): a point of a body that is not dead and is seen from the eye, and
/// how wide the body is there.
struct AimTarget {
    glm::vec3 point{0.0f};
    float radius = 0.3f;
};

/// The help a gamepad's aim gets for one frame (ADR-0192): the share of the stick's turn kept, less over a target, and
/// the radians the view turns toward it, as yaw and pitch.
struct AimHelp {
    float kept = 1.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;
};

/// Meters: a target further off is not helped onto.
inline constexpr float kAimAssistRange = 25.0f;
/// input.aim_assist's default: a small help, half of the most there is.
inline constexpr double kAimAssistDefault = 0.5;
/// Of a breed's height, where its target is: the chest.
inline constexpr float kAimHeight = 0.62f;

/// The help for a look from the eye by its yaw and pitch (as math::FromYawPitchRoll turns -z), toward the target
/// nearest the middle of the view among those near enough to it: within the target's width and a little more, as
/// seen, between 1.5 and 8 degrees. Over it the stick turns slower, the more so the nearer the middle; and the view is
/// pulled toward it, but only while the player turns or walks (activity, the sticks' push from 0 to 1), so that the
/// view never moves by itself. strength is the help's, from 0, none, to 1.
[[nodiscard]] AimHelp HelpAim(const glm::vec3& eye, float yaw, float pitch, std::span<const AimTarget> targets,
                              float activity, float strength, float delta);

} // namespace sandbox
