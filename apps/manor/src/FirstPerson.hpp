// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/input/InputState.hpp>
#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <string>

#include "Factory.hpp"

namespace manor {

// The manor seen through its player's eyes (ADR-0177). What says that there is a body is how the
// view moves, more than what is seen of it (FirstPersonBody.hpp). The head rises and falls with each step, in time with
// the sound of the step; it leans into a run and against a stop, dips on landing, breathes, and takes a blow. The
// weapon is carried, not fixed to the screen: it trails a turn, is lowered at a run, comes away from a wall, and is
// raised to the eye to aim.
//
// What is here is the motion as numbers, with no scene: it is tested as such.

/// A value pulled to a target as by a spring. frequency is in turns a second; damping is its share of what stops it
/// without passing the target: 1 settles straight, less rings.
struct Spring {
    float value = 0.0f;
    float velocity = 0.0f;

    void Step(float target, float frequency, float damping, float delta);
};

/// How the first person's body moves: a walk of 1.6 m/s and a run of 4.3, reached and lost over a few steps, a jump
/// of half a meter under the earth's pull, and a run that only goes forward.
[[nodiscard]] sandbox::Movement FirstPersonMovement();

/// Meters the eyes are still under (below zero) or over a stair's step, a fixed step later: they catch up at the
/// pace a stair rises under feet going at that speed, so that stairs are a slope to the eye.
[[nodiscard]] float StairLag(float lag, float speed, float step);

/// Meters between two footsteps at a speed across the ground: short steps at a walk, long ones at a run, shorter
/// crouched.
[[nodiscard]] float StrideAt(float speed, bool crouching);

/// Where the head is in its steps: meters to the right and up, and radians of pitch and roll.
struct Bob {
    glm::vec2 offset{0.0f};
    float pitch = 0.0f;
    float roll = 0.0f;
};

/// The head's motion at a point of the gait (sandbox::Player::gait: footsteps walked, and how far into the next),
/// at a speed. It is lowest just after each footstep and highest between two, sways to the side of the foot that
/// stands, and nods. A run bounces higher and lands harder than a walk; crouched, it sways more than it bounces. limp,
/// from 0 to 1, drops every other step deeper.
[[nodiscard]] Bob HeadBob(double gait, float speed, bool crouching, float limp);

/// What the view is told each frame of the body it rides.
struct ViewInput {
    /// Meters a second across the ground, in the space of the way the player faces: to the right, and forward.
    glm::vec2 velocity{0.0f};
    float verticalSpeed = 0.0f;
    bool grounded = true;
    bool crouching = false;
    bool dead = false;
    /// The aim is held, and the weapon free to be raised.
    bool aiming = false;
    /// The run is held and the body runs.
    bool running = false;
    bool reloading = false;
    /// Something holds her (ADR-0222), and the side it throws her to, the one she last pushed to: -1 or 1.
    bool grabbed = false;
    int pushes = 0;
    /// The weapon in hand is held by hands that are seen (ADR-0178): they take it through a reload.
    bool hands = false;
    /// And it is a long one, held where its own clips are made for (ADR-0237).
    bool longWeapon = false;
    double gait = 0.0;
    /// Radians the view turned this frame, to the left and up.
    glm::vec2 turned{0.0f};
    /// From 0, dying, to 1.
    float health = 1.0f;
    /// This frame: the speed of the fall that just ended, in meters a second; a jump that started; a shot; and a
    /// blow, from -1, the left, to 1, the right.
    float landed = 0.0f;
    bool jumped = false;
    bool shot = false;
    std::optional<float> hurt;
    /// Meters to what stands in front of the eyes.
    float clearance = 10.0f;
    /// How much of the motion a player wants (view.camera_shake), from 0 to 1. What tells where the body is stays:
    /// a landing's dip in part, and the weapon; the stance and the stairs are the game's (sandbox::Player).
    float shake = 1.0f;
};

/// What the view keeps from frame to frame.
struct ViewState {
    bool started = false;
    float time = 0.0f;
    /// How much the steps move the head, from 0 standing to 1 walking, and the speed they move it by.
    float moving = 0.0f;
    float speed = 0.0f;
    float forward = 0.0f;
    Spring landing;
    Spring strafe;
    Spring lean;
    Spring hurtRoll;
    Spring hurtPitch;
    Spring grabbed;
    Spring pushed;
    Spring fallen;
    /// Which side a dying player falls to.
    float fallSide = 1.0f;
    /// Breath: where it is in its turn, and how short it is, from 0 at rest to 1 after a long run.
    float breath = 0.0f;
    float exertion = 0.0f;
    // The weapon.
    Spring aim;
    Spring carried;
    Spring crouched;
    Spring reload;
    Spring swayYaw;
    Spring swayPitch;
    Spring lift;
    Spring wall;
    Spring kickYaw;
    Spring kickRoll;
    /// From 0, just raised or moving, to 1, held still: the shots tighten with it.
    float focus = 0.0f;
    float sinceShot = 10.0f;
    std::uint32_t seed = 0x9E3779B9U;
};

/// What the view gives back: what to add to the eyes and to the weapon, how far the view is drawn in, how wide the
/// shots spread, as a share of the weapon's own, and how open the reticle is, from 0 to 1.
struct ViewOutput {
    sandbox::ViewMotion view;
    sandbox::HoldMotion hold;
    float zoom = 1.0f;
    float spread = 1.0f;
    float reticle = 1.0f;
};

/// A frame of the view.
[[nodiscard]] ViewOutput StepView(ViewState& state, const ViewInput& input, float delta);

/// What the first person reads its actions from. The input and the actions outlive the scene.
struct FirstPersonSetup {
    const daidalos::input::InputState* input = nullptr;
    const daidalos::input::ActionMap* actions = nullptr;
    /// Aims as if the aim were held: for captures and tests, which send no input.
    bool holdAim = false;
    /// The handgun with the hands that hold it (ADR-0178), a model under the asset root; empty for the handgun alone.
    std::string hands;
    /// And the rifle (ADR-0237).
    std::string rifleHands;
    /// Her own model (ADR-0243), for mirrors, shadows and a look down; empty for none.
    std::string body;
};

/// Gives the scene's player its first-person view (ADR-0177): the head's motion and the weapon's, the body's own
/// way of moving, the aim that raises the weapon's sights to the eye, and the quick turn. The player's entity is
/// its eyes and its camera, as in the factory.
[[nodiscard]] daidalos::core::Result<void> AddFirstPerson(daidalos::scene::Scene& scene, const FirstPersonSetup& setup);

/// The first person's reticle at the hip: a small white dot (ADR-0232), and with ticks four of them round it, apart by
/// how wide the shots would go. With the sights raised, they are the reticle.
void DrawFirstPersonReticle(daidalos::ui::Canvas& canvas, daidalos::scene::Scene& scene, bool ticks);

} // namespace manor
