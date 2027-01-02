// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Grab.hpp"

#include <daidalos/math/Axes.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {

// What a push takes of the way, what any other button does, what a second loses, and the seconds a button is held.
constexpr float kPush = 0.13f;
constexpr float kPress = 0.1f;
constexpr float kLoses = 0.22f;
constexpr float kHeldFor = 2.6f;
// Of an ankle held (ADR-0243): how high over the sole it is, how far it is pulled off its rung, how long that takes,
// and how far a push of hers kicks it back up.
constexpr float kAnkleOver = 0.11f;
constexpr float kPulled = 0.09f;
constexpr float kPulledIn = 0.25f;
constexpr float kKicks = 0.13f;

} // namespace

Shaken Shake(Struggle& struggle, int side, bool pressed, float seconds) {
    struggle.free = std::max(struggle.free - (kLoses * seconds), 0.0f);
    struggle.idle += seconds;
    const bool pushes = side != 0 && side != struggle.side;
    struggle.side = side;
    if (!pushes && !pressed) {
        return Shaken::Nothing;
    }
    struggle.idle = 0.0f;
    if (pushes && side != struggle.thrown) {
        struggle.thrown = side;
        struggle.free = std::min(struggle.free + kPush, 1.0f);
        return Shaken::Push;
    }
    struggle.free = std::min(struggle.free + kPress, 1.0f);
    return Shaken::Press;
}

bool ShakeByHolding(Struggle& struggle, bool held, float seconds) {
    const float change = held ? seconds / kHeldFor : -kLoses * seconds;
    struggle.free = std::clamp(struggle.free + change, 0.0f, 1.0f);
    struggle.idle = held ? 0.0f : struggle.idle + seconds;
    return struggle.free >= 1.0f;
}

bool TellsHow(const Struggle& struggle, bool knows) {
    return !knows && struggle.idle >= kTellsAfter;
}

int BitesBetween(float before, float after) {
    const auto by = [](float time) {
        return time < kFirstBite ? 0 : 1 + static_cast<int>(std::floor((time - kFirstBite) / kNextBite));
    };
    return by(after) - by(before);
}

bool ReachesAnkle(const glm::vec3& ankle, const glm::vec3& feet, float yaw) {
    const glm::vec3 to = ankle - feet;
    const float away = std::hypot(to.x, to.z);
    if (to.y < kAnkleLowest || to.y > kAnkleHighest || away > kAnkleReach) {
        return false;
    }
    // Right over it there is no way to face.
    return away < 0.2f || ((-std::sin(yaw) * to.x) - (std::cos(yaw) * to.z)) / away > 0.5f;
}

glm::vec3 AnklePulled(const Grab& grab, const glm::vec3& towards) {
    const float length = glm::length(towards);
    if (length < 1e-3f) {
        return glm::vec3(0.0f);
    }
    const float taut = std::clamp(grab.held / kPulledIn, 0.0f, 1.0f);
    return (towards / length * kPulled * taut) + (daidalos::math::kUp * kKicks * grab.forced);
}

glm::vec3 AnkleOf(const daidalos::animation::Climb& climb, daidalos::animation::Limb foot) {
    const daidalos::animation::Grip& grip = climb.Pose().limbs[static_cast<std::size_t>(foot)];
    // Behind the middle of the sole.
    return grip.at + (grip.turn * glm::vec3(0.0f, kAnkleOver, 0.08f));
}

} // namespace sandbox
