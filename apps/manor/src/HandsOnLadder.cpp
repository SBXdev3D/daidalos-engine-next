// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HandsOnLadder.hpp"

#include <daidalos/math/Axes.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cmath>

namespace manor {

using namespace daidalos;
using animation::Hold;

namespace {

// In the space of her left hand's bone, as make_reach_clips.py prints them: across the palm to the first finger, out of
// the palm, and what a climb's grip is on, held on a rung, on a rail, and by the open palm. The fingers are along +Y.
constexpr glm::vec3 kAcross{-0.7045f, 0.0f, 0.7097f};
constexpr glm::vec3 kOut{0.7097f, 0.0f, 0.7045f};
constexpr glm::vec3 kOnRung{0.0140f, 0.0554f, 0.0136f};
constexpr glm::vec3 kOnRail{0.0240f, 0.0604f, 0.0091f};
constexpr glm::vec3 kOpen{0.016f, 0.070f, 0.030f};
constexpr float kClosed = 0.5f; // Closed more than this, the fingers hold.
// From between her eyes to her right shoulder, in her body's axes.
constexpr glm::vec3 kShoulderOfBody{0.20f, -0.27f, 0.06f};
// Where her arm ends, out of her view: the metres a sleeve is wide about her shoulder, from how far outside her view it
// starts to go, and how far it goes at most.
constexpr float kSleeve = 0.09f;
constexpr float kComesIn = 0.15f;
constexpr float kAwayAtMost = 0.45f;
constexpr float kLeavesAtLeast = 0.2f; // Of a metre back, towards the lower edge: less than that gets it nowhere.
// By her side and before her, from her shoulder in her body's axes: out of a look over that shoulder.
constexpr glm::vec3 kBySide{0.03f, -0.45f, -0.20f};
// Her elbows hang down, out and back.
constexpr glm::vec3 kElbow{0.75f, -0.65f, 0.35f};
// Her upper arm and her forearm, in meters.
constexpr float kUpperArm = 0.25f;
constexpr float kForearm = 0.24f;
// How far a wrist gives, in radians, so that the hand goes on from the forearm: about what it holds, and aside, across
// the palm; for a rung, and for a rail. A hand that swings to its next hold gives more.
constexpr glm::vec2 kGivesOnRung{0.5f, 0.35f};
constexpr glm::vec2 kGivesOnRail{0.35f, 0.4f};
constexpr float kGivesFree = 0.5f;
// How much an elbow goes where the hand would have it, rather than where it hangs.
constexpr float kBehindHand = 0.75f;
// And straight down, while the arm hangs by her side.
constexpr glm::vec3 kElbowBySide{0.1f, -0.9f, 0.1f};

glm::vec3 Side(glm::vec3 left, bool right) {
    left.x = right ? -left.x : left.x;
    return left;
}

/// Where the elbow is of an arm from a shoulder to a wrist, bent towards a place.
glm::vec3 ElbowOf(const glm::vec3& shoulder, const glm::vec3& wrist, const glm::vec3& towards) {
    const glm::vec3 to = wrist - shoulder;
    const float length = glm::clamp(glm::length(to), 0.02f, kUpperArm + kForearm - 0.001f);
    const glm::vec3 along = glm::normalize(to);
    const float ahead = ((kUpperArm * kUpperArm) - (kForearm * kForearm) + (length * length)) / (2.0f * length);
    const glm::vec3 bend = towards - shoulder;
    const glm::vec3 aside = bend - (along * glm::dot(bend, along));
    const float out = std::sqrt(std::max((kUpperArm * kUpperArm) - (ahead * ahead), 0.0f));
    return shoulder + (along * ahead) + (glm::normalize(aside) * out);
}

/// How far to turn about an axis to have one direction go as near another as it can, and no further than so many
/// radians. What is beyond that is given up gently, so that a hand never stops dead.
glm::quat Gives(const glm::vec3& from, const glm::vec3& to, const glm::vec3& axis, float most) {
    const glm::vec3 a = from - (axis * glm::dot(from, axis));
    const glm::vec3 b = to - (axis * glm::dot(to, axis));
    const float angle = std::atan2(glm::dot(glm::cross(a, b), axis), glm::dot(a, b));
    // The nearer the other is to the axis, the less it says.
    return glm::angleAxis(most * std::tanh(angle / most) * glm::min(glm::length(b) * 2.0f, 1.0f), axis);
}

} // namespace

ArmOnLadder HoldLadder(const animation::Grip& grip, bool right, const glm::vec3& shoulder, const glm::quat& body) {
    // The bone's own axes to the grip's: the fingers ahead (-Z), the palm down (-Y), and the first finger's side.
    const glm::mat3 bone(Side(kAcross, right), math::kUp, Side(kOut, right));
    const glm::mat3 held(right ? -math::kRight : math::kRight, math::kForward, -math::kUp);
    const glm::quat stiff = glm::normalize(grip.turn * glm::quat_cast(held * glm::transpose(bone)));
    const glm::vec3 closed = grip.hold == Hold::Rung ? kOnRung : kOnRail;
    const glm::vec3 at = Side(glm::mix(kOpen, closed, grip.closed), right);
    const glm::vec3 side = body * (kBySide * glm::vec3(right ? 1.0f : -1.0f, 1.0f, 1.0f));
    ArmOnLadder arm;
    arm.hand = stiff;
    const glm::vec3 hangs =
        shoulder + (body * (glm::mix(kElbowBySide, kElbow, grip.weight) * glm::vec3(right ? 1.0f : -1.0f, 1.0f, 1.0f)));
    // The hand turns round what it holds until it goes on from the forearm, as far as a wrist gives: which moves the
    // wrist, and so the forearm a little.
    const glm::vec2 gives =
        (grip.hold == Hold::Rung ? kGivesOnRung : kGivesOnRail) * (1.0f + (kGivesFree * (1.0f - grip.closed)));
    for (int time = 0; time < 3; ++time) {
        const glm::vec3 wrist = grip.at - (arm.hand * at);
        // The elbow goes behind the hand, so that the forearm runs into it straight.
        arm.elbow = glm::mix(hangs, wrist - (arm.hand * math::kUp * kForearm), kBehindHand * grip.weight);
        const glm::vec3 forearm = glm::normalize(wrist - ElbowOf(shoulder, wrist, arm.elbow));
        const glm::quat round = Gives(stiff * math::kUp, forearm, grip.turn * math::kRight, gives.x);
        const glm::vec3 palm = round * (grip.turn * math::kUp);
        arm.hand = glm::normalize(Gives(round * (stiff * math::kUp), forearm, palm, gives.y) * round * stiff);
    }
    arm.wrist = glm::mix(shoulder + side, grip.at - (arm.hand * at), grip.weight);
    return arm;
}

std::string_view FingersOn(const animation::Grip& grip, bool right) {
    if (grip.closed < kClosed || grip.weight < kClosed) {
        return right ? "grip_open_r" : "grip_open_l";
    }
    if (grip.hold == Hold::Rung) {
        return right ? "grip_rung_r" : "grip_rung_l";
    }
    return right ? "grip_rail_r" : "grip_rail_l";
}

glm::quat BackOnLadder(const animation::ClimbPose& pose) {
    return pose.turn * glm::angleAxis(-pose.lean, math::kRight);
}

glm::vec3 ShoulderOnLadder(const glm::vec3& eyes, const glm::quat& back, bool right) {
    return eyes + (back * (kShoulderOfBody * glm::vec3(right ? 1.0f : -1.0f, 1.0f, 1.0f)));
}

float ShoulderAway(const glm::vec3& shoulder, const glm::quat& look, const glm::vec2& sees) {
    const glm::vec3 ahead = look * math::kForward;
    const glm::vec3 over = look * math::kUp;
    const glm::vec3 back = glm::normalize(glm::cross(look * math::kRight, math::kUp));
    const float depth = glm::dot(shoulder, ahead);
    // Under the lower edge of her view, by as much as a sleeve is wide.
    const float inside = glm::dot(shoulder, over) + (depth * sees.y) + kSleeve;
    const float leaves = -(glm::dot(back, over) + (glm::dot(back, ahead) * sees.y));
    if (inside <= 0.0f || leaves < kLeavesAtLeast) {
        return 0.0f;
    }
    // One that comes into her view from a side, or from over it, is on its way before it is there.
    const float before = std::max(depth, 0.0f);
    const float aside = std::abs(glm::dot(shoulder, look * math::kRight)) - (before * sees.x) - kSleeve;
    const float above = glm::dot(shoulder, over) - (before * sees.y) - kSleeve;
    const float share =
        (1.0f - glm::smoothstep(0.0f, kComesIn, aside)) * (1.0f - glm::smoothstep(0.0f, kComesIn, above));
    return std::min(inside / leaves, kAwayAtMost) * share;
}

} // namespace manor
