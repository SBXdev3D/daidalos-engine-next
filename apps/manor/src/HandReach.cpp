// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HandReach.hpp"

#include <daidalos/math/Axes.hpp>

#include <glm/common.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace manor {

namespace {

// From the shoulder to the side the elbow hangs, in the space of the look.
constexpr glm::vec3 kElbow{-0.30f, -0.60f, 0.05f};
// The arm from the shoulder to the wrist, not quite straight.
constexpr float kArm = 0.465f + kShoulderReaches;
// The thumb's side up and towards her, the palm to the right: she sees what her fingers do.
constexpr glm::vec3 kAcross{0.42f, 0.80f, 0.42f};
// A hand that pinches: its thumb's side to her eyes, and what it adds to the forearm's way.
constexpr glm::vec3 kShownAcross{-0.10f, 0.45f, 1.0f};
constexpr glm::vec3 kShownWay{0.35f, 0.50f, 0.20f};
// How far the fingers of a palm that pushes lean to its right.
constexpr float kFlatLeans = 0.13f;
// She leans to what is further from her eyes than this, by this much at most.
constexpr float kNear = 0.62f;
constexpr float kNearDoor = 1.05f;
constexpr float kLeans = 0.54f;

// How far above the straight way the hand goes into furniture.
constexpr float kGoesOver = 0.14f;

float Smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - (2.0f * x));
}

float Shows(Touch touch) {
    switch (touch) {
    case Touch::Pinch:
    case Touch::Take:
        return 1.0f;
    case Touch::Rummage:
        return 0.15f;
    case Touch::Press:
    case Touch::Push:
        break;
    }
    return 0.0f;
}

} // namespace

Touch TouchOf(const game::Use& use) {
    switch (use.kind) {
    case game::UseKind::Search:
        return use.handle ? Touch::Pinch : Touch::Rummage;
    case game::UseKind::Open:
    case game::UseKind::Close:
    case game::UseKind::Turn:
    case game::UseKind::PutFuse:
        return Touch::Pinch;
    case game::UseKind::SwitchOn:
    case game::UseKind::SwitchOff:
    case game::UseKind::CallLift:
    case game::UseKind::RideLift:
        return Touch::Press;
    default:
        return Touch::Take;
    }
}

std::string_view FingersOf(const HandReach& reach) {
    // They close as the hand arrives, from wherever it came.
    const bool there = reach.time >= kHandArrives && reach.moving >= kHandArrives;
    switch (reach.touch) {
    case Touch::Pinch:
        return there ? "reach_pinch" : "reach_out";
    case Touch::Take:
        return there ? "reach_take" : "reach_out";
    case Touch::Press:
        return "reach_point";
    case Touch::Push:
        return "reach_let_go";
    case Touch::Rummage:
        return there ? "reach_take" : "reach_let_go";
    }
    return "reach_out";
}

glm::vec3 HeldAt(Touch touch) {
    // As make_reach_clips.py prints them; and the middle of the palm.
    if (touch == Touch::Push) {
        return {-0.004f, 0.057f, 0.021f};
    }
    return touch == Touch::Press ? glm::vec3(-0.0070f, 0.1567f, 0.0452f) : glm::vec3(0.0404f, 0.0955f, 0.0339f);
}

float ShownOf(const HandReach& reach) {
    return glm::mix(reach.shownFrom, Shows(reach.touch), Smooth(reach.moving / kHandArrives));
}

float ReachWeight(float time) {
    if (time < 0.0f) {
        return 0.0f;
    }
    if (time < kHandArrives) {
        // It leaves fast and slows as it arrives.
        const float left = 1.0f - (time / kHandArrives);
        return 1.0f - (left * left);
    }
    return 1.0f - Smooth((time - kHandReaches - kHandStays) / kHandReturns);
}

void ReachOn(HandReach& reach, const glm::vec3& place, Touch touch) {
    const float weight = ReachWeight(reach.time);
    reach.from = weight > 0.0f ? PlaceOf(reach) : place;
    reach.shownFrom = weight > 0.0f ? ShownOf(reach) : Shows(touch);
    reach.moving = 0.0f;
    reach.place = place;
    reach.touch = touch;
    // As far out as it is: the way out's time for that weight.
    reach.time = kHandArrives * (1.0f - std::sqrt(1.0f - weight));
}

glm::vec3 PlaceOf(const HandReach& reach) {
    const float way = Smooth(reach.moving / kHandArrives);
    // Into a drawer it goes over the front.
    const float over = reach.touch == Touch::Rummage ? kGoesOver * std::sin(way * glm::pi<float>()) : 0.0f;
    return glm::mix(reach.from, reach.place, way) + (daidalos::math::kUp * over);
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

ArmReach ReachFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look, const glm::vec3& shoulder,
                  float hand, float shown, const glm::vec3& flat, bool right) {
    const glm::vec3 to = place - eyes;
    const float distance = glm::length(to);
    const glm::vec3 sight = distance > 1e-3f ? to / distance : look * glm::vec3(0.0f, 0.0f, -1.0f);
    // How far along the sight the arm goes: where the line leaves the ball it can reach.
    const glm::vec3 from = eyes - shoulder;
    const float along = glm::dot(from, sight);
    const float left = (along * along) - glm::dot(from, from) + ((kArm + hand) * (kArm + hand));
    const float most = left > 0.0f ? std::sqrt(left) - along : 0.0f;
    const glm::vec3 fingertips = eyes + (sight * std::min(distance, most));
    // The hand goes on where the forearm goes, a little raised to where she looks; or across her sight, from the left
    // and below, as far as a wrist bends.
    const glm::vec3 way = fingertips - shoulder;
    const float side = right ? -1.0f : 1.0f;
    const glm::vec3 mirrored(side, 1.0f, 1.0f);
    const glm::vec3 fingers = glm::normalize((glm::length(way) > 1e-3f ? glm::normalize(way) : sight) +
                                             glm::mix(sight * 0.6f, look * (kShownWay * mirrored), shown));
    if (glm::dot(flat, flat) > 0.5f) {
        // Along what it lies on, whichever way that has turned.
        const glm::vec3 across = glm::cross(daidalos::math::kUp, flat) * side;
        const glm::vec3 up = glm::normalize(daidalos::math::kUp + (across * kFlatLeans));
        return {.wrist = fingertips - (up * hand),
                .elbow = shoulder + (look * (kElbow * mirrored)),
                .fingers = up,
                .across = across};
    }
    return {.wrist = fingertips - (fingers * hand),
            .elbow = shoulder + (look * (kElbow * mirrored)),
            .fingers = fingers,
            .across = look * (glm::mix(kAcross, kShownAcross, shown) * mirrored)};
}

float LeanFor(float distance, bool door) {
    return std::clamp(distance - (door ? kNearDoor : kNear), 0.0f, kLeans);
}

} // namespace manor
