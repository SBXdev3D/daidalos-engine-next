// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/input/InputState.hpp>
#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>

#include <glm/vec3.hpp>

#include <string_view>

namespace manor {

/// The manor's own actions (ADR-0145), after the factory's: aiming, which alone lets the gun fire, swapping the
/// camera's shoulder, and the quick turn. AimTrigger is the gamepad's left trigger.
enum ManorAction : daidalos::input::Action {
    Aim = 64,
    SwapShoulder,
    QuickTurn,
    AimTrigger,
    /// The inventory's screen (ADR-0150), and the map's (ADR-0151).
    OpenInventory,
    OpenMap,
};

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

/// What the third person shows, and what it reads its actions from. The input and the actions outlive the scene.
struct ThirdPersonSetup {
    /// The character's glTF under the asset root.
    std::string_view model;
    /// The pistol she holds, under the asset root.
    std::string_view pistol;
    const daidalos::input::InputState* input = nullptr;
    const daidalos::input::ActionMap* actions = nullptr;
    /// Aims as if the aim were held: for captures and tests, which send no input.
    bool holdAim = false;
};

/// Gives the scene's player a body seen from behind (ADR-0144, ADR-0145): the character model at its feet, turning
/// to face where it goes and animated by its speed, its feet set on steps by IK, a camera on a spring arm over a
/// shoulder that walls pull in, and a pistol in its hand that fires only while it aims. The player's own entity stays
/// its eyes, for doors and pickups; its shots go to the point the camera's centre sees.
[[nodiscard]] daidalos::core::Result<void> AddThirdPerson(daidalos::scene::Scene& scene, const ThirdPersonSetup& setup);

/// How wide the reticle opens, from 0 (steady, tight) to 1, for an aim held this long still, moving or turning.
[[nodiscard]] float ReticleOpening(float focus);

/// The aiming reticle (ADR-0145): four ticks around the centre, apart by how steady the aim is; nothing while not
/// aiming.
void DrawReticle(daidalos::ui::Canvas& canvas, daidalos::scene::Scene& scene);

} // namespace manor
