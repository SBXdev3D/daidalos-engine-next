// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HandReach.hpp"

#include <daidalos/math/Axes.hpp>

#include <glm/common.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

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
// Furniture's: the thumb over a small knob and the first finger hooked under it, and the same for a wider one; the
// fingers round the left edge of a door that stands ajar; and her palm up, the fingers up into
// a cup, or their ends under the edge of a lid.
constexpr KnobGrip kSmall{.inHand = {0.0107f, 0.1139f, 0.0376f},
                          .way = {0.676f, 0.091f, -0.731f},
                          .across = {0.637f, 0.769f, 0.046f},
                          .points = {0.403f, 0.157f, -0.902f},
                          .comes = {-0.355f, -0.609f, 0.710f},
                          .rest = 0.0f,
                          .turn = 0.0f,
                          .hangs = 0.22f};
constexpr KnobGrip kWide{.inHand = {0.0059f, 0.1140f, 0.0455f},
                         .way = {0.716f, 0.108f, -0.690f},
                         .across = {0.625f, 0.780f, 0.007f},
                         .points = {0.404f, 0.115f, -0.907f},
                         .comes = {-0.355f, -0.609f, 0.710f},
                         .rest = 0.0f,
                         .turn = 0.0f,
                         .hangs = 0.22f};
constexpr KnobGrip kEdge{.inHand = {0.0285f, 0.0738f, 0.0195f},
                         .way = {0.624f, 0.294f, -0.724f},
                         .across = {-0.088f, 0.996f, 0.009f},
                         .points = {0.233f, 0.366f, -0.901f},
                         .comes = {-0.745f, -0.298f, 0.596f},
                         .rest = 0.0f,
                         .turn = 0.0f,
                         .hangs = 0.0f};
constexpr KnobGrip kCup{.inHand = {0.0561f, 0.1021f, 0.0240f},
                        .way = {0.208f, 0.468f, -0.859f},
                        .across = {-0.945f, 0.065f, -0.322f},
                        .points = {-0.015f, 0.006f, -1.000f},
                        .comes = {0.054f, -0.870f, 0.490f},
                        .rest = 0.0f,
                        .turn = 0.0f,
                        .hangs = 0.0f};
constexpr KnobGrip kLid{.inHand = {0.0700f, 0.1272f, 0.0232f},
                        .way = {0.313f, 0.428f, -0.848f},
                        .across = {-0.914f, 0.066f, -0.399f},
                        .points = {0.068f, -0.004f, -0.998f},
                        .comes = {0.0f, -0.35f, 0.93f},
                        .rest = 0.0f,
                        .turn = 0.0f,
                        .hangs = 0.0f};
const KnobGrip& GripOn(const game::KnobLies& knob) {
    switch (knob.grip) {
    case game::Grip::Small:
        return kSmall;
    case game::Grip::Wide:
        return kWide;
    case game::Grip::Edge:
        return kEdge;
    case game::Grip::Cup:
        return kCup;
    case game::Grip::Lid:
        return kLid;
    case game::Grip::Door:
        break;
    }
    return knob.edgeLeft ? kFromOver : kFromBelow;
}
// From how far it comes, and when.
constexpr float kKnobFar = 0.16f;
// It leaves the door as well, for its way home to be clear of it.
constexpr float kKnobOff = 0.10f;
constexpr float kKnobComes = 0.12f;
constexpr float kKnobThere = 0.36f;
// Furniture's knob is reached as the fingers close on it, which they start to do before.
// And is left by this much of that way.
constexpr float kHandleOff = 0.35f;
constexpr float kHandleCloses = 0.28f;
constexpr float kHandleThere = 0.42f;
// Into a drawer her hand goes ahead and down, and feels about so far to each side, so often in a second.
constexpr float kDown = 0.33f;
constexpr float kFeelsAside = 0.028f;
constexpr float kFeelsRate = 9.0f;
constexpr float kFurtherIn = 0.05f;
// How much it goes round the knob to where she stands once the door has swung.
constexpr float kKnobToHer = 0.12f;
// And how much furniture's door turns in her fingers, which do not go round with it.
constexpr float kTurnsInHand = 0.55f;
// Her arm bends: the forearm goes on from the hand, this much against the way from her side, which is so far down and
// to the left of her eyes; and her shoulder is there too, for her elbow to bend as it does.
constexpr float kOnFromHand = 0.6f;
constexpr float kFromSide = 0.6f;
constexpr glm::vec2 kSide{-0.05f, -0.62f};
// To a drawer her elbow is out to her left, and her wrist is straight.
constexpr glm::vec2 kAside{-0.40f, -0.42f};
// Under a cup nearer her side, her palm up.
constexpr glm::vec2 kUnder{-0.24f, -0.50f};
constexpr glm::vec2 kShoulderAt{-0.16f, -0.60f};
constexpr float kShoulderBack = 0.15f;
// To something high, as far as her eyes, it comes up from below, or it would fill her view.
constexpr float kLow = -0.45f;
constexpr float kHigh = -0.10f;
constexpr glm::vec3 kUpToHigh{0.24f, 0.74f, 0.63f};
// And her hand points up with it, by so much.
constexpr float kTurnsUp = 0.55f;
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

// Out of a drawer her hand lifts out of there by this much of its way aside, before it goes home.
constexpr float kLifts = 1.3f;
constexpr float kLiftsIn = 0.26f;
// Over its front, her arm is so far clear of it, her elbow so much behind her hand rather than out to her left, and it
// goes down by this much for each metre.
constexpr float kOverFront = 0.055f;
constexpr float kElbowIn = 0.55f;
constexpr float kLeastSlope = 0.10f;
constexpr float kMostSlope = 0.36f;
// Round a door that swings she takes longer: her hand first backs off past its edge, by this much, where it does not
// meet her, and then goes round it; on its way home it is so far back along that. And her arm is so far on the open
// side of the door.
constexpr float kArrivesRound = 0.48f;
constexpr float kPastEdge = 0.11f;
constexpr float kBacksOff = 0.16f;
constexpr float kOutAgain = 0.60f;
constexpr float kBesideLeaf = 0.07f;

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
// What the whole hand does on a handle, one after another.
enum class Holds : std::uint8_t { Comes, Closes, Eases, Leads, Leaves };
constexpr std::size_t kGrips = 7;
constexpr std::array<std::array<std::string_view, 5>, kGrips> kHolds{{
    {"reach_under", "reach_knob", "reach_ease", "reach_led", "reach_off"},
    {"reach_under_over", "reach_knob_over", "reach_ease_over", "reach_led_over", "reach_off_over"},
    {"reach_under_small", "reach_knob_small", "reach_ease_small", "reach_led_small", "reach_off_small"},
    {"reach_under_wide", "reach_knob_wide", "reach_ease_wide", "reach_led_wide", "reach_off_wide"},
    {"reach_under_edge", "reach_knob_edge", "reach_ease_edge", "reach_led_edge", "reach_off_edge"},
    {"reach_under_cup", "reach_knob_cup", "reach_ease_cup", "reach_led_cup", "reach_off_cup"},
    {"reach_under_lid", "reach_knob_lid", "reach_ease_lid", "reach_led_lid", "reach_off_lid"},
}};

std::string_view KnobFingers(const HandReach& reach) {
    const bool door = reach.knob.grip == game::Grip::Door;
    const std::size_t grip = door ? (reach.knob.edgeLeft ? 1U : 0U) : static_cast<std::size_t>(reach.knob.grip) + 1U;
    const Holds holds = reach.leaves > 0.0f                                  ? Holds::Leaves
                        : reach.moving < (door ? kKnobThere : kHandleCloses) ? Holds::Comes
                        : reach.swings > kKnobLed                            ? Holds::Leads
                        : reach.swings > kKnobEases                          ? Holds::Eases
                                                                             : Holds::Closes;
    return kHolds[grip][static_cast<std::size_t>(holds)];
}
} // namespace

std::string_view FingersOf(const HandReach& reach) {
    // They close as the hand arrives, from wherever it came.
    const bool there = reach.time >= kHandArrives && reach.moving >= kHandArrives;
    const bool leaves = reach.time > kHandReaches + kHandStays;
    switch (reach.touch) {
    case Touch::Pinch:
        return there ? "reach_pinch" : "reach_out";
    case Touch::Take:
        return leaves ? "reach_home" : there ? "reach_take" : "reach_out";
    case Touch::Press:
        return "reach_point";
    case Touch::Push:
        return leaves ? "reach_rest" : "reach_palm";
    case Touch::Knob:
        return KnobFingers(reach);
    case Touch::Rummage:
        return leaves ? "reach_home" : "reach_feel";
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
    if (touch == Touch::Rummage) {
        return {0.0279f, 0.1607f, 0.0110f};
    }
    return touch == Touch::Press ? glm::vec3(-0.0070f, 0.1567f, 0.0452f) : glm::vec3(0.0404f, 0.0955f, 0.0339f);
}

float ArrivesIn(const HandReach& reach) {
    return reach.touch == Touch::Rummage && reach.way.past == WayIn::Past::Leaf ? kArrivesRound : kHandArrives;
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
    const float way = Smooth(reach.moving / ArrivesIn(reach));
    if (reach.touch == Touch::Rummage && reach.way.past == WayIn::Past::Leaf) {
        // About the hinge, seen from above: out past the edge first, and then round to the inside.
        const auto seen = [&reach](const glm::vec3& place) {
            const glm::vec3 off = place - reach.way.hinge;
            return glm::vec2(glm::length(glm::vec2(off.x, off.z)), std::atan2(off.z, off.x));
        };
        // And out of there the same way, as far as past the edge again.
        const float leaves = Smooth((reach.time - kHandReaches) / kLiftsIn);
        const float time = glm::mix(std::min(reach.moving / kArrivesRound, 1.0f), kOutAgain, leaves);
        const glm::vec2 from = seen(reach.from);
        const glm::vec2 to = seen(reach.place);
        const float turn = std::remainder(to.y - from.y, glm::two_pi<float>());
        const float angle = from.y + (turn * Smooth((time - 0.3f) / 0.7f));
        const float past = reach.way.width + kPastEdge;
        const float in = glm::mix(past, to.x, Smooth((time - 0.55f) / 0.45f));
        const float far = glm::mix(from.x, in, Smooth(time / 0.35f));
        return {reach.way.hinge.x + (far * std::cos(angle)),
                glm::mix(reach.from.y, reach.place.y, Smooth(time)) -
                    (reach.way.drops * std::sin(Smooth(time) * glm::pi<float>())),
                reach.way.hinge.z + (far * std::sin(angle))};
    }
    // Into furniture it goes over a drawer's front or round a door, and back out the same way.
    const float leaves = kLifts * Smooth((reach.time - kHandReaches) / kLiftsIn);
    const float aside = reach.touch == Touch::Rummage ? std::sin(way * glm::pi<float>()) + leaves : 0.0f;
    return glm::mix(reach.from, reach.place, way) + (reach.way.round * aside);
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
        reach.leaves = std::min(
            reach.leaves + (seconds / (reach.knob.grip == game::Grip::Door ? kKnobLeaves : kHandleLeaves)), 1.0f);
        if (reach.leaves >= 1.0f) {
            // Off it, the hand goes on home without a stop.
            reach.time = std::max(reach.time, kHandReaches + kHandStays);
        }
    }
}

namespace {
/// How high a place is for her, 0 (below her chest) to 1 (as her eyes).
float HighFor(const glm::vec3& place, const glm::vec3& eyes) {
    return Smooth((place.y - eyes.y - kLow) / (kHigh - kLow));
}

/// Her arm behind a hand: the forearm goes on from it, and from her side, and the upper arm from there to her
/// shoulder. A slope, if it is given, is how far the forearm goes down for each metre along the floor.
struct ArmBehind {
    glm::vec3 elbow{0.0f};
    glm::vec3 shoulder{0.0f};
};
ArmBehind BehindHand(const glm::vec3& wrist, const glm::vec3& points, const glm::vec3& ahead, const glm::vec3& eyes,
                     const glm::vec2& side, std::optional<float> slope = std::nullopt) {
    const glm::vec3 up = daidalos::math::kUp;
    const glm::vec3 right = glm::cross(ahead, up);
    const auto at = [&](const glm::vec2& place) { return eyes + (right * place.x) + (up * place.y); };
    const glm::vec3 from = glm::normalize((points * kOnFromHand) + (glm::normalize(wrist - at(side)) * kFromSide));
    const glm::vec3 rises = (right * kUpToHigh.x) + (up * kUpToHigh.y) + (ahead * kUpToHigh.z);
    glm::vec3 forearm = glm::normalize(glm::mix(from, rises, HighFor(wrist, eyes)));
    if (slope.has_value()) {
        // With her elbow in, or it would stand in her view.
        const glm::vec3 level = glm::normalize(glm::vec3(forearm.x, 0.0f, forearm.z));
        forearm = glm::normalize(glm::normalize(glm::mix(level, ahead, kElbowIn)) - (up * *slope));
    }
    const glm::vec3 elbow = wrist - (forearm * kForearm);
    return {.elbow = elbow,
            .shoulder = elbow + (glm::normalize(at(kShoulderAt) - (ahead * kShoulderBack) - elbow) * kUpperArm)};
}

/// The part of a way along the floor, or another when there is none.
glm::vec3 Level(const glm::vec3& way, const glm::vec3& otherwise) {
    const glm::vec3 flat = way - (daidalos::math::kUp * glm::dot(way, daidalos::math::kUp));
    return glm::length(flat) > 1e-3f ? glm::normalize(flat) : otherwise;
}
} // namespace

ArmReach ReachKnob(const HandReach& reach, const glm::vec3& eyes, const glm::quat& look) {
    const glm::vec3 place = PlaceOf(reach);
    const KnobGrip& grip = GripOn(reach.knob);
    const float hand = glm::length(grip.inHand);
    const glm::vec3 up = daidalos::math::kUp;
    // Out of the door, a little to her.
    const bool edge = reach.knob.grip == game::Grip::Edge;
    const float round = kKnobToHer * Smooth(reach.swings / kKnobGoesRound);
    // A furniture's door turns in her fingers, which go round with it only in part.
    const bool turns = glm::dot(reach.shut, reach.shut) > 0.5f;
    const glm::vec3 out = Level(turns ? glm::mix(reach.knob.out, reach.shut, kTurnsInHand)
                                      : glm::mix(reach.knob.out, Level(eyes - place, reach.knob.out), round),
                                glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 right = glm::cross(up, out);
    // Under a lid that rises her hand tips up, half as far: its palm goes on pushing.
    const float risen = reach.knob.grip == game::Grip::Lid ? std::asin(std::clamp(reach.knob.out.y, 0.0f, 1.0f)) : 0.0f;
    const glm::vec3 front = (out * std::cos(0.5f * risen)) - (up * std::sin(0.5f * risen));
    const glm::quat seen = glm::quat_cast(glm::mat3(right, glm::cross(front, right), front));
    const auto aroundKnob = [](float angle) { return glm::angleAxis(angle, glm::vec3(0.0f, 0.0f, 1.0f)); };
    const float turned = grip.turn * Smooth(reach.turned);
    // No hand is still: with the door it gives a little to and fro.
    const float gives = Smooth(reach.swings / 0.4f) * (1.0f - reach.leaves);
    const float sways =
        gives * ((0.05f * std::sin(2.3f * reach.moving)) + (0.03f * std::sin((4.1f * reach.moving) + 1.1f)));
    // It comes open, hanging a little from the wrist, along the way that is clear; and leaves the same way, once the
    // fingers are open.
    const float there = reach.knob.grip == game::Grip::Door ? kKnobThere : kHandleThere;
    const float comes = 1.0f - Smooth((reach.moving - kKnobComes) / (there - kKnobComes));
    const float goes = Smooth((reach.leaves - 0.35f) / 0.65f);
    const float away = std::max(comes, goes * (reach.knob.grip == game::Grip::Door ? 1.0f : kHandleOff));
    const bool pinched = reach.knob.grip == game::Grip::Small || reach.knob.grip == game::Grip::Wide;
    const glm::vec2 side = reach.knob.grip == game::Grip::Cup ? kUnder : pinched || edge ? kAside : kSide;
    const float rest = grip.rest + (pinched ? kTurnsUp * HighFor(place, eyes) : 0.0f);
    const glm::quat from = seen * aroundKnob(rest + (0.5f * turned));
    const glm::quat lies = seen * aroundKnob(rest + turned + sways + (grip.hangs * comes * comes));
    const glm::vec3 fingers = lies * grip.way;
    glm::vec3 wrist =
        place + (from * grip.comes * (kKnobFar * away)) + (out * (kKnobOff * away * away)) - (fingers * hand);
    if (reach.way.past == WayIn::Past::Leaf) {
        // Off a door that swings on, past its edge.
        wrist += Level(place - reach.way.hinge, out) * (kBacksOff * goes);
    }
    const ArmBehind behind =
        BehindHand(wrist, from * grip.points, Level(look * daidalos::math::kForward, -out), eyes, side);
    return {.wrist = wrist,
            .elbow = behind.elbow,
            .fingers = fingers,
            .across = lies * grip.across,
            .shoulder = behind.shoulder};
}

ArmReach ReachIn(const HandReach& reach, const glm::vec3& eyes, const glm::quat& look) {
    const glm::vec3 up = daidalos::math::kUp;
    const glm::vec3 faces = Level(look * daidalos::math::kForward, glm::vec3(0.0f, 0.0f, -1.0f));
    const float there = Smooth((reach.moving - (kHandArrives * 0.8f)) / 0.15f);
    const float feels = there * std::sin(kFeelsRate * (reach.moving - kHandArrives));
    const glm::vec3 over = PlaceOf(reach);
    // From her side to it: what is on her left is seen from its right, and her hand still goes up the view.
    const glm::vec3 side = eyes + (glm::cross(faces, up) * kShoulder.x);
    const glm::vec3 ahead = glm::normalize(faces + Level(over - side, faces));
    const glm::vec3 right = glm::cross(ahead, up);
    glm::vec3 place = over + (((right * 1.0f) + (ahead * 0.5f)) * (kFeelsAside * feels)) +
                      (ahead * (kFurtherIn * there)) -
                      (up * (0.01f * there * std::sin((1.7f * kFeelsRate * reach.moving) + 1.0f)));
    glm::vec3 fingers = glm::normalize(ahead - (up * glm::mix(kDown, -0.55f, HighFor(over, eyes))) +
                                       (right * (0.16f + (0.12f * feels))));
    const float hand = glm::length(HeldAt(Touch::Rummage));
    std::optional<float> slope;
    if (reach.way.past == WayIn::Past::Front) {
        // Hand and forearm lie in one line over the front, no steeper than she still sees along them: what is deeper
        // she feels for from higher up.
        const float in = std::max(glm::dot(place - reach.way.at, ahead), 0.5f * hand);
        const float above = reach.way.top + kOverFront - place.y;
        slope = std::clamp(above / in, kLeastSlope, kMostSlope);
        place.y += std::max(above - (*slope * in), 0.0f);
        fingers = glm::normalize(Level(fingers, ahead) - (up * *slope));
    }
    const glm::vec3 wrist = place - (fingers * hand);
    ArmBehind behind = BehindHand(wrist, fingers, ahead, eyes, kAside, slope);
    if (reach.way.past == WayIn::Past::Leaf) {
        // Once it stands out from the piece, and not while it still faces her.
        const float stands = Smooth((0.75f + glm::dot(reach.way.out, ahead)) / 0.5f);
        for (glm::vec3* joint : {&behind.elbow, &behind.shoulder}) {
            const float beside = glm::dot(reach.way.at - *joint, reach.way.out);
            *joint -= reach.way.out * (stands * std::max(kBesideLeaf - beside, 0.0f));
        }
    }
    return {.wrist = wrist,
            .elbow = behind.elbow,
            .fingers = fingers,
            .across = glm::normalize(right + (up * (0.12f + (0.1f * feels)))),
            .shoulder = behind.shoulder};
}

ArmReach Between(const ArmReach& was, const ArmReach& is, float way) {
    const float share = Smooth(way);
    ArmReach arm{.wrist = glm::mix(was.wrist, is.wrist, share),
                 .elbow = glm::mix(was.elbow, is.elbow, share),
                 .fingers = is.fingers,
                 .across = is.across,
                 .shoulder = is.shoulder};
    if (was.shoulder.has_value() && is.shoulder.has_value()) {
        arm.shoulder = glm::mix(*was.shoulder, *is.shoulder, share);
    }
    return arm;
}

glm::quat TurnedBetween(const glm::quat& was, const glm::quat& is, const glm::vec3& side, float way) {
    const float share = Smooth(way);
    const glm::vec3 from = was * side;
    const glm::vec3 to = is * side;
    if (glm::dot(from, to) > 0.3f) {
        return glm::slerp(was, is, share);
    }
    // Half way there, turned on so that the thumb's side is up.
    const glm::quat half = glm::slerp(was, is, 0.5f);
    const glm::vec3 up = daidalos::math::kUp;
    const glm::quat upright = glm::quat(glm::normalize(half * side), up) * half;
    return glm::slerp(glm::slerp(was, upright, share), glm::slerp(upright, is, share), share);
}

float LeanFor(float distance, bool door, bool knob) {
    return std::clamp(distance - (knob ? kNearKnob : door ? kNearDoor : kNear), 0.0f, kLeans);
}

} // namespace manor
