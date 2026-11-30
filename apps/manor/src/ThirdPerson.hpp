// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Scene.hpp>

#include <glm/vec3.hpp>

#include <string_view>

namespace manor {

/// The spring arm's place behind the shoulder (ADR-0144), from the pivot at the head and the way the camera looks.
struct ArmPose {
    glm::vec3 pivot{0.0f};
    glm::vec3 camera{0.0f};
};

/// Where the camera goes for a pivot, a view (yaw, pitch) and an arm length, over the right shoulder: offset meters
/// to the right of the pivot, then back along the view. A wall closer than the arm (distance from the pivot towards
/// the camera, if any) pulls the camera in front of it by margin.
[[nodiscard]] ArmPose PlaceArm(const glm::vec3& head, float yaw, float pitch, float length, float offset,
                               float wallDistance, float margin);

/// Turns a yaw towards another by at most step radians, the short way round.
[[nodiscard]] float TurnTowards(float yaw, float target, float step);

/// Gives the scene's player a body seen from behind (ADR-0144): the character model at its feet, turning to face
/// where it goes and animated by its speed, its feet set on steps by IK, and a camera on a spring arm over its right
/// shoulder that walls pull in. The player's own entity stays its eyes, for doors, pickups and shots; its
/// first-person weapons are hidden. model is the character's glTF under the asset root.
[[nodiscard]] daidalos::core::Result<void> AddThirdPerson(daidalos::scene::Scene& scene, std::string_view model);

} // namespace manor
