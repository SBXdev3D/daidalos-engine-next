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
constexpr float kFlatLeans = 0.45f;
// How a whole hand is on a door's round knob. The ways are as she sees the door: to the right, up, and out of it
// (make_reach_clips.py prints them).
struct KnobGrip {
    // Where the knob is in her hand, and the ways from her wrist to it, across her palm and along her fingers' first
    // bones.
    glm::vec3 inHand;
    glm::vec3 way;
    glm::vec3 across;
    glm::vec3 points;
    // The way her open hand comes to it and leaves it, past which nothing of the hand meets the knob.
    glm::vec3 comes;
    // Radians round the knob, whose every side is the same: that the hand lies from where it was found, that it turns
    // the knob by, and that it is turned from there as it comes.
    float rest;
    float turn;
    float hangs;
};
// From her left and below, her palm up, for a knob before her or on her right.
constexpr KnobGrip kFromBelow{.inHand = {0.0292f, 0.0639f, 0.0423f},
                              .way = {0.787f, 0.609f, 0.098f},
                              .across = {-0.015f, 0.736f, -0.677f},
                              .points = {0.922f, 0.145f, -0.358f},
                              .comes = {-0.752f, -0.551f, 0.361f},
                              .rest = 0.25f,
                              .turn = -0.50f,
                              .hangs = -0.45f};
// From before it with her palm over it, where the door's frame is on the knob's left: her arm would be in the frame.
constexpr KnobGrip kFromOver{.inHand = {0.0418f, 0.0722f, 0.0252f},
                             .way = {-0.210f, 0.067f, -0.975f},
                             .across = {0.897f, 0.293f, -0.330f},
                             .points = {-0.114f, 0.611f, -0.783f},
                             .comes = {0.100f, -0.300f, 0.949f},
                             .rest = -0.10f,
                             .turn = 0.50f,
                             .hangs = 0.45f};
const KnobGrip& GripOn(const game::KnobLies& knob) {
    return knob.edgeLeft ? kFromOver : kFromBelow;
}
// From how far it comes, and when.
constexpr float kKnobFar = 0.16f;
// It leaves the door as well, for its way home to be clear of it.
constexpr float kKnobOff = 0.10f;
constexpr float kKnobComes = 0.12f;
constexpr float kKnobThere = 0.36f;
// How much it goes round the knob to where she stands once the door has swung.
constexpr float kKnobToHer = 0.12f;
// Her arm bends: the forearm goes on from the hand, this much against the way from her side, which is so far down and
// to the left of her eyes; and her shoulder is there too, for her elbow to bend as it does.
constexpr float kOnFromHand = 0.6f;
constexpr float kFromSide = 0.6f;
constexpr glm::vec2 kSide{-0.05f, -0.62f};
constexpr glm::vec2 kShoulderAt{-0.16f, -0.60f};
constexpr float kShoulderBack = 0.15f;
constexpr float kForearm = 0.228f;
constexpr float kUpperArm = 0.2533f;
// Seconds with the door until the fingers loosen, until they only move a little, and until the hand has gone round as
// far as it does.
constexpr float kKnobEases = 0.20f;
constexpr float kKnobLed = 0.60f;
constexpr float kKnobGoesRound = 0.70f;
// She leans to what is further from her eyes than this, by this much at most.
constexpr float kNear = 0.62f;
constexpr float kNearDoor = 1.05f;
constexpr float kNearKnob = 0.58f;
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
    case Touch::Knob:
        break;
    }
    return 0.0f;
}

} // namespace

Touch TouchOf(const game::Use& use) {
    if (use.knob.has_value()) {
        return Touch::Knob;
    }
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

namespace {
std::string_view KnobFingers(const HandReach& reach) {
    const bool over = reach.knob.edgeLeft;
    if (reach.leaves > 0.0f) {
        return over ? "reach_off_over" : "reach_off";
    }
    if (reach.moving < kKnobThere) {
        return over ? "reach_under_over" : "reach_under";
    }
    if (reach.swings > kKnobLed) {
        return over ? "reach_led_over" : "reach_led";
    }
    if (reach.swings > kKnobEases) {
        return over ? "reach_ease_over" : "reach_ease";
    }
    return over ? "reach_knob_over" : "reach_knob";
}
} // namespace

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
        return reach.time > kHandReaches + kHandStays ? "reach_rest" : "reach_palm";
    case Touch::Knob:
        return KnobFingers(reach);
    case Touch::Rummage:
        return there ? "reach_take" : "reach_let_go";
    }
    return "reach_out";
}

glm::vec3 HeldAt(Touch touch, const game::KnobLies& knob) {
    // As make_reach_clips.py prints them; and the middle of the palm.
    if (touch == Touch::Push) {
        return {-0.004f, 0.057f, 0.021f};
    }
    if (touch == Touch::Knob) {
        return GripOn(knob).inHand;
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
    reach.turned = 0.0f;
    reach.swings = 0.0f;
    reach.leaves = 0.0f;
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

namespace {

/// A place as near to a thing as a hand of this length gets, on the line to it from the eyes, and the way along it.
struct Fingertips {
    glm::vec3 at{0.0f};
    glm::vec3 sight{0.0f, 0.0f, -1.0f};
};
Fingertips FingertipsFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look,
                         const glm::vec3& shoulder, float hand) {
    const glm::vec3 to = place - eyes;
    const float distance = glm::length(to);
    const glm::vec3 sight = distance > 1e-3f ? to / distance : look * glm::vec3(0.0f, 0.0f, -1.0f);
    // How far along the sight the arm goes: where the line leaves the ball it can reach.
    const glm::vec3 from = eyes - shoulder;
    const float along = glm::dot(from, sight);
    const float left = (along * along) - glm::dot(from, from) + ((kArm + hand) * (kArm + hand));
    const float most = left > 0.0f ? std::sqrt(left) - along : 0.0f;
    return {.at = eyes + (sight * std::min(distance, most)), .sight = sight};
}

} // namespace

ArmReach ReachFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look, const glm::vec3& shoulder,
                  float hand, float shown, const glm::vec3& flat, bool right) {
    const auto [fingertips, sight] = FingertipsFor(place, eyes, look, shoulder, hand);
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

void TurnKnob(HandReach& reach, float seconds, bool on) {
    reach.turned = std::clamp(reach.turned + (on ? seconds / kKnobTurns : -seconds / kKnobReturns), 0.0f, 1.0f);
}

void LeaveKnob(HandReach& reach, float seconds) {
    if (reach.touch == Touch::Knob && reach.Active()) {
        reach.leaves = std::min(reach.leaves + (seconds / kKnobLeaves), 1.0f);
        if (reach.leaves >= 1.0f) {
            // Off it, the hand goes on home without a stop.
            reach.time = std::max(reach.time, kHandReaches + kHandStays);
        }
    }
}

ArmReach ReachKnob(const HandReach& reach, const glm::vec3& eyes, const glm::quat& look) {
    const glm::vec3 place = PlaceOf(reach);
    const KnobGrip& grip = GripOn(reach.knob);
    const float hand = glm::length(grip.inHand);
    const glm::vec3 up = daidalos::math::kUp;
    const auto level = [&up](const glm::vec3& way, const glm::vec3& otherwise) {
        const glm::vec3 flat = way - (up * glm::dot(way, up));
        return glm::length(flat) > 1e-3f ? glm::normalize(flat) : otherwise;
    };
    // Out of the door, a little to her.
    const float round = kKnobToHer * Smooth(reach.swings / kKnobGoesRound);
    const glm::vec3 out =
        level(glm::mix(reach.knob.out, level(eyes - place, reach.knob.out), round), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::quat seen = glm::quat_cast(glm::mat3(glm::cross(up, out), up, out));
    const auto aroundKnob = [](float angle) { return glm::angleAxis(angle, glm::vec3(0.0f, 0.0f, 1.0f)); };
    const float turned = grip.turn * Smooth(reach.turned);
    // No hand is still: with the door it gives a little to and fro.
    const float gives = Smooth(reach.swings / 0.4f) * (1.0f - reach.leaves);
    const float sways =
        gives * ((0.05f * std::sin(2.3f * reach.moving)) + (0.03f * std::sin((4.1f * reach.moving) + 1.1f)));
    // It comes open, hanging a little from the wrist, along the way that is clear; and leaves the same way, once the
    // fingers are open.
    const float comes = 1.0f - Smooth((reach.moving - kKnobComes) / (kKnobThere - kKnobComes));
    const float goes = Smooth((reach.leaves - 0.35f) / 0.65f);
    const float away = std::max(comes, goes);
    const glm::quat from = seen * aroundKnob(grip.rest + (0.5f * turned));
    const glm::quat lies = seen * aroundKnob(grip.rest + turned + sways + (grip.hangs * comes * comes));
    const glm::vec3 fingers = lies * grip.way;
    const glm::vec3 wrist =
        place + (from * grip.comes * (kKnobFar * away)) + (out * (kKnobOff * away * away)) - (fingers * hand);
    // The forearm goes on from the hand and from her side, and the upper arm from there to her shoulder.
    const glm::vec3 ahead = level(look * daidalos::math::kForward, -out);
    const glm::vec3 right = glm::cross(ahead, up);
    const auto at = [&](const glm::vec2& place2) { return eyes + (right * place2.x) + (up * place2.y); };
    const glm::vec3 forearm =
        glm::normalize((from * grip.points * kOnFromHand) + (glm::normalize(wrist - at(kSide)) * kFromSide));
    const glm::vec3 elbow = wrist - (forearm * kForearm);
    return {.wrist = wrist,
            .elbow = elbow,
            .fingers = fingers,
            .across = lies * grip.across,
            .shoulder = elbow + (glm::normalize(at(kShoulderAt) - (ahead * kShoulderBack) - elbow) * kUpperArm)};
}

float LeanFor(float distance, bool door, bool knob) {
    return std::clamp(distance - (knob ? kNearKnob : door ? kNearDoor : kNear), 0.0f, kLeans);
}

} // namespace manor
