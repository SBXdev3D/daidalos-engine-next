// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Grab.hpp"

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {

// What a push takes of the way, what a second loses, and the seconds a button is held.
constexpr float kPush = 0.13f;
constexpr float kLoses = 0.22f;
constexpr float kHeldFor = 2.6f;

} // namespace

bool Shake(Struggle& struggle, int side, float seconds) {
    struggle.free = std::max(struggle.free - (kLoses * seconds), 0.0f);
    if (side != 0 && side != struggle.side) {
        struggle.side = side;
        struggle.free = std::min(struggle.free + kPush, 1.0f);
    }
    return struggle.free >= 1.0f;
}

bool ShakeByHolding(Struggle& struggle, bool held, float seconds) {
    const float change = held ? seconds / kHeldFor : -kLoses * seconds;
    struggle.free = std::clamp(struggle.free + change, 0.0f, 1.0f);
    return struggle.free >= 1.0f;
}

int BitesBetween(float before, float after) {
    const auto by = [](float time) {
        return time < kFirstBite ? 0 : 1 + static_cast<int>(std::floor((time - kFirstBite) / kNextBite));
    };
    return by(after) - by(before);
}

} // namespace sandbox
