// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HandsOnLadder.hpp"

#include <daidalos/math/Axes.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

namespace manor {

using namespace daidalos;
using animation::Hold;

namespace {

// In the space of her left hand's bone, as make_reach_clips.py prints them: across the palm to the first finger, out of
// the palm, and what a climb's grip is on, held on a rung, on a rail, and by the open palm. The fingers are along +Y.
constexpr glm::vec3 kAcross{-0.7045f, 0.0f, 0.7097f};
constexpr glm::vec3 kOut{0.7097f, 0.0f, 0.7045f};
constexpr glm::vec3 kOnRung{0.0206f, 0.0510f, 0.0064f};
constexpr glm::vec3 kOnRail{-0.0036f, 0.0558f, 0.0313f};
constexpr glm::vec3 kOpen{0.016f, 0.070f, 0.030f};
constexpr float kClosed = 0.5f; // Closed more than this, the fingers hold.
// From between her eyes to her right shoulder, in her body's axes.
constexpr glm::vec3 kShoulderOfBody{0.20f, -0.27f, 0.06f};
// By her side and before her, from her shoulder in her body's axes: out of a look over that shoulder.
constexpr glm::vec3 kBySide{0.03f, -0.45f, -0.20f};
// Her elbows hang down and out.
constexpr glm::vec3 kElbow{0.45f, -0.8f, 0.3f};
// And straight down, while the arm hangs by her side.
constexpr glm::vec3 kElbowBySide{0.1f, -0.9f, 0.1f};

glm::vec3 Side(glm::vec3 left, bool right) {
    left.x = right ? -left.x : left.x;
    return left;
}

} // namespace

ArmOnLadder HoldLadder(const animation::Grip& grip, bool right, const glm::vec3& shoulder, const glm::quat& body) {
    // The bone's own axes to the grip's: the fingers ahead (-Z), the palm down (-Y), and the first finger's side.
    const glm::mat3 bone(Side(kAcross, right), math::kUp, Side(kOut, right));
    const glm::mat3 held(right ? -math::kRight : math::kRight, math::kForward, -math::kUp);
    const glm::quat turn = glm::normalize(grip.turn * glm::quat_cast(held * glm::transpose(bone)));
    const glm::vec3 closed = grip.hold == Hold::Rung ? kOnRung : kOnRail;
    const glm::vec3 at = Side(glm::mix(kOpen, closed, grip.closed), right);
    const glm::vec3 side = body * (kBySide * glm::vec3(right ? 1.0f : -1.0f, 1.0f, 1.0f));
    ArmOnLadder arm;
    arm.wrist = glm::mix(shoulder + side, grip.at - (turn * at), grip.weight);
    arm.hand = turn;
    arm.elbow =
        shoulder + (body * (glm::mix(kElbowBySide, kElbow, grip.weight) * glm::vec3(right ? 1.0f : -1.0f, 1.0f, 1.0f)));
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

} // namespace manor
