// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <game/world/Use.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>

namespace manor {

// Her left hand goes to what she uses (ADR-0239): out, on it for a moment, and back to where it was. As numbers, so
// that it is tested without a scene.

/// Seconds it takes to get there, stays, and takes back.
inline constexpr float kHandReaches = 0.2f;
inline constexpr float kHandStays = 0.16f;
inline constexpr float kHandReturns = 0.38f;

/// How a hand meets a thing: flat fingers that push or press, or closed on it.
enum class Touch : std::uint8_t { Open, Grip };
[[nodiscard]] Touch TouchOf(game::UseKind kind);

struct HandReach {
    glm::vec3 place{0.0f};
    /// Where it was as it left for there, when it was already out, and the seconds since.
    glm::vec3 from{0.0f};
    float moving = kHandReaches;
    Touch touch = Touch::Open;
    /// Seconds since it left, or below 0 while it does nothing.
    float time = -1.0f;

    [[nodiscard]] bool Active() const { return time >= 0.0f; }
    /// It has touched the thing: what grips has closed.
    [[nodiscard]] bool Touches() const { return time >= kHandReaches * 0.75f; }
};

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
struct ArmReach {
    glm::vec3 wrist{0.0f};
    glm::vec3 elbow{0.0f};
    /// The way the fingers point, and the way across the palm to the first of them.
    glm::vec3 fingers{0.0f, 0.0f, -1.0f};
    glm::vec3 across{1.0f, 0.0f, 0.0f};
};
[[nodiscard]] ArmReach ReachFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look,
                                const glm::vec3& shoulder);

/// From the eyes to the left shoulder, in the space of the look.
inline constexpr glm::vec3 kShoulder{-0.17f, -0.23f, -0.02f};
/// Meters the body leans towards a thing this far from the eyes.
[[nodiscard]] float LeanFor(float distance);

} // namespace manor
