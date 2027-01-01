// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <game/world/Use.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string_view>

namespace manor {

// Her left hand goes to what she uses (ADR-0239): out, on it for a moment, and back to where it was. As numbers, so
// that it is tested without a scene.

/// Seconds until it is there, until it has closed on the thing, which is then used, how long it stays, and how long it
/// takes back.
inline constexpr float kHandArrives = 0.30f;
inline constexpr float kHandReaches = 0.42f;
inline constexpr float kHandStays = 0.14f;
inline constexpr float kHandReturns = 0.38f;

/// What the fingers do on a thing: they pinch a knob, close on what is taken, or one of them presses; and in a drawer
/// or a cupboard, they let the knob go, spread, and close. On a door that her body opens, the palm lies flat.
enum class Touch : std::uint8_t { Pinch, Take, Press, Rummage, Push };
[[nodiscard]] Touch TouchOf(const game::Use& use);

/// How far her shoulder goes along with an arm that reaches far.
inline constexpr float kShoulderReaches = 0.34f;

struct HandReach {
    glm::vec3 place{0.0f};
    /// Where it was as it left for there, when it was already out, and the seconds since.
    glm::vec3 from{0.0f};
    float moving = kHandArrives;
    /// How much the hand showed her its thumb's side when it went for this.
    float shownFrom = 0.0f;
    Touch touch = Touch::Take;
    /// It is a door's knob: she keeps her head back from the leaf.
    bool door = false;
    /// Out of what a palm pushes, towards her.
    glm::vec3 flat{0.0f, 0.0f, 1.0f};
    /// Seconds since it left, or below 0 while it does nothing.
    float time = -1.0f;

    [[nodiscard]] bool Active() const { return time >= 0.0f; }
};

/// The clip that has the fingers do what they do now (make_reach_clips.py).
[[nodiscard]] std::string_view FingersOf(const HandReach& reach);
/// Where in the space of the hand's bone a thing is held by them.
[[nodiscard]] glm::vec3 HeldAt(Touch touch);

/// How much the hand turns its thumb's side to her eyes, from 0 to 1: she sees what she pinches, and one that goes
/// into a drawer or presses points ahead.
[[nodiscard]] float ShownOf(const HandReach& reach);

/// How much of the way the hand is there, from 0 to 1, at a time since it left: quick to go, slower to come back.
[[nodiscard]] float ReachWeight(float time);
/// Sends the hand to a thing: out, or on from where it is.
void ReachOn(HandReach& reach, const glm::vec3& place, Touch touch);
/// The place it is over now.
[[nodiscard]] glm::vec3 PlaceOf(const HandReach& reach);
/// Moves its time on; held, it stays on the thing; past its way back, it does nothing again.
void StepReach(HandReach& reach, float seconds, bool held = false);

/// Where the wrist goes, the side the elbow bends to and how the hand is turned, in the world. The fingers are on the
/// thing, or, when it is further than the arm goes, before it on the line from the eyes, where they are seen on it.
/// hand is how far from the wrist they hold it, shown what ShownOf says, and flat, unless
/// it is zero, the way out of what a palm pushes, its fingers up. For her right hand, all of it is the other way round.
struct ArmReach {
    glm::vec3 wrist{0.0f};
    glm::vec3 elbow{0.0f};
    /// The way from the wrist to what is held, and the way across the palm to the first of them.
    glm::vec3 fingers{0.0f, 0.0f, -1.0f};
    glm::vec3 across{1.0f, 0.0f, 0.0f};
};
[[nodiscard]] ArmReach ReachFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look,
                                const glm::vec3& shoulder, float hand, float shown,
                                const glm::vec3& flat = glm::vec3(0.0f), bool right = false);

/// From the eyes to the left shoulder, in the space of the look.
inline constexpr glm::vec3 kShoulder{-0.17f, -0.23f, -0.02f};
/// Meters the body leans towards a thing this far from the eyes.
[[nodiscard]] float LeanFor(float distance, bool door = false);

} // namespace manor
