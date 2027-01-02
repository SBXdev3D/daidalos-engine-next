// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <string_view>

// Her own two hands on a ladder, as her eyes see them (ADR-0240): the climb says what each holds, this how the bare
// arms' model holds it. The shapes of her fingers are clips (make_reach_clips.py).
namespace manor {

/// Where a hand's bone goes and how it is turned, and the side its elbow bends to, in the world.
struct ArmOnLadder {
    glm::vec3 wrist{0.0f};
    glm::quat hand{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 elbow{0.0f};
};

/// An arm that holds what a climb says, the hand going on from the forearm as far as a wrist gives. Where the climb
/// does not have the hand, it hangs by her side.
[[nodiscard]] ArmOnLadder HoldLadder(const daidalos::animation::Grip& grip, bool right, const glm::vec3& shoulder,
                                     const glm::quat& body);

/// The clip that has the fingers hold it, or open on their way to the next.
[[nodiscard]] std::string_view FingersOn(const daidalos::animation::Grip& grip, bool right);

/// Where her shoulder is, in the world: under and a little behind her eyes, whatever way she looks.
[[nodiscard]] glm::vec3 ShoulderOnLadder(const glm::vec3& eyes, const glm::quat& back, bool right);
/// How far back, across the ground, a shoulder goes so that she does not see where that arm ends, whatever way she
/// looks: 0 for one that is out of her view. The shoulder is from her eyes, in the world; the tangents are of half her
/// view, to the side and upwards.
[[nodiscard]] float ShoulderAway(const glm::vec3& shoulder, const glm::quat& look, const glm::vec2& sees);
/// The way her back is turned.
[[nodiscard]] glm::quat BackOnLadder(const daidalos::animation::ClimbPose& pose);

} // namespace manor
