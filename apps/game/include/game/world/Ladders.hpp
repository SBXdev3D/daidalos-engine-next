// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Ladders.hpp>

#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <optional>

#include "Carrier.hpp"

// Who explores a level climbs its ladders (ADR-0240): got on with the action button, a rung at a time by hands and
// feet, and slid down. The climb itself is the engine's (scene::Climber, ADR-0220); this is who decides it, and the
// eyes that ride it.
namespace game {

/// Meters a second up or down, and in a hurry.
inline constexpr float kClimbSpeed = 0.5f;
inline constexpr float kClimbFast = 0.85f;

/// What is asked of a climb this frame: up above 0, down below, by how much from 0 to 1; in a hurry, which slides down
/// from high enough; and to let go.
struct ClimbWish {
    float along = 0.0f;
    bool hurries = false;
    bool letsGo = false;
};

/// The body on the ladder, if they are on one.
[[nodiscard]] const daidalos::scene::Climber* OnLadder(const daidalos::ecs::World& world, daidalos::ecs::Entity entity);

/// Has them get on the end of a ladder in their reach. False when there is none.
bool GetOnLadder(daidalos::ecs::World& world, daidalos::ecs::Entity entity, Carrier& carrier);

/// Their climb on a frame, before the scene moves it: what they ask of it, where their feet and their eyes are
/// (Carrier::feet, climbEyes), and off it once it is over, or let go (Carrier::thrownOff). eyeHeight is as they stand,
/// and shake how much of the climb's own rise the view takes, from 0 to 1.
void UpdateLadders(daidalos::ecs::World& world, daidalos::ecs::Entity entity, Carrier& carrier, const ClimbWish& wish,
                   float eyeHeight, float shake, float delta);

/// Turns their view with the body, and keeps it to what a neck can do: a side look as they climb, over the shoulder at
/// rest. After their own look moved it.
void TurnOnLadder(const daidalos::animation::Climb& climb, Carrier& carrier, float delta);

/// How far over their shoulder they look, from 0 to 1, by the angle between the view and the ladder: the hand on that
/// side lets go. And where the eyes of a body on a ladder are, in the world.
[[nodiscard]] float OverShoulder(float angle);
[[nodiscard]] glm::vec3 EyesOnLadder(const daidalos::animation::Climb& climb, float eyeHeight, float angle);

/// From which rung of a ladder they could look at a place at rest, and where their eyes are then: the lowest whose eyes
/// satisfy it. None when a neck does not turn so far, or nothing satisfies it.
struct LadderView {
    std::uint32_t rung = 0;
    glm::vec3 eyes{0.0f};
};
[[nodiscard]] std::optional<LadderView> LowestView(const daidalos::animation::Climb& climb, float eyeHeight,
                                                   const glm::vec3& place,
                                                   const std::function<bool(const glm::vec3& eyes)>& satisfies);

/// Where one on a ladder stands in a saved game, at its nearer end, and their rung; and back on it, on that rung.
struct LadderPlace {
    daidalos::animation::Standing stands;
    std::uint32_t rung = 0;
};
[[nodiscard]] LadderPlace PlaceOnLadder(const daidalos::animation::Climb& climb);
bool BackOnLadder(daidalos::ecs::World& world, daidalos::ecs::Entity entity, Carrier& carrier, std::uint32_t rung);

} // namespace game
