// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HandReach.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace manor {

namespace {

// From the shoulder to the side the elbow hangs, in the space of the look.
constexpr glm::vec3 kElbow{-0.30f, -0.60f, 0.05f};
// The arm from the shoulder to the wrist, not quite straight, and from the wrist to the fingers as they take a thing.
constexpr float kArm = 0.465f;
constexpr float kFingers = 0.15f;
// The palm half down, half inwards: the thumb's side is up and to the right.
constexpr glm::vec3 kAcross{0.80f, 0.60f, 0.0f};
// She leans to what is further from her eyes than this, by this much at most.
constexpr float kNear = 0.72f;
constexpr float kLeans = 0.24f;

float Smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - (2.0f * x));
}

} // namespace

Touch TouchOf(game::UseKind kind) {
    switch (kind) {
    case game::UseKind::Open:
    case game::UseKind::Close:
    case game::UseKind::Take:
    case game::UseKind::Turn:
    case game::UseKind::PutFuse:
        return Touch::Grip;
    default:
        return Touch::Open;
    }
}

float ReachWeight(float time) {
    if (time < 0.0f) {
        return 0.0f;
    }
    if (time < kHandReaches) {
        // It leaves fast and slows as it arrives.
        const float left = 1.0f - (time / kHandReaches);
        return 1.0f - (left * left);
    }
    return 1.0f - Smooth((time - kHandReaches - kHandStays) / kHandReturns);
}

void ReachOn(HandReach& reach, const glm::vec3& place, Touch touch) {
    const float weight = ReachWeight(reach.time);
    reach.from = weight > 0.0f ? PlaceOf(reach) : place;
    reach.moving = 0.0f;
    reach.place = place;
    reach.touch = touch;
    // As far out as it is: the way out's time for that weight.
    reach.time = kHandReaches * (1.0f - std::sqrt(1.0f - weight));
}

glm::vec3 PlaceOf(const HandReach& reach) {
    return glm::mix(reach.from, reach.place, Smooth(reach.moving / kHandReaches));
}

void StepReach(HandReach& reach, float seconds, bool held) {
    if (!reach.Active()) {
        return;
    }
    reach.time += seconds;
    reach.moving += seconds;
    if (held) {
        reach.time = std::min(reach.time, kHandReaches);
    }
    if (reach.time >= kHandReaches + kHandStays + kHandReturns) {
        reach.time = -1.0f;
    }
}

ArmReach ReachFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look, const glm::vec3& shoulder) {
    const glm::vec3 to = place - eyes;
    const float distance = glm::length(to);
    const glm::vec3 sight = distance > 1e-3f ? to / distance : look * glm::vec3(0.0f, 0.0f, -1.0f);
    // How far along the sight the arm goes: where the line leaves the ball it can reach.
    const glm::vec3 from = eyes - shoulder;
    const float along = glm::dot(from, sight);
    const float left = (along * along) - glm::dot(from, from) + ((kArm + kFingers) * (kArm + kFingers));
    const float most = left > 0.0f ? std::sqrt(left) - along : 0.0f;
    const glm::vec3 fingertips = eyes + (sight * std::min(distance, most));
    // The hand goes on where the forearm goes, a little raised to where she looks.
    const glm::vec3 way = fingertips - shoulder;
    const glm::vec3 fingers = glm::normalize((glm::length(way) > 1e-3f ? glm::normalize(way) : sight) + (sight * 0.6f));
    return {.wrist = fingertips - (fingers * kFingers),
            .elbow = shoulder + (look * kElbow),
            .fingers = fingers,
            .across = look * kAcross};
}

float LeanFor(float distance) {
    return std::clamp(distance - kNear, 0.0f, kLeans);
}

} // namespace manor
