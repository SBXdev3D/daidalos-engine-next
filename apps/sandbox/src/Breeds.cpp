// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Breeds.hpp"

#include <glm/trigonometric.hpp>

namespace sandbox {

namespace {

// The legacy demo's unit, in metres: the dead's reach was measured in it.
constexpr float kLegacyUnit = 0.35f;

constexpr Breed kDead{
    .walkSpeed = 1.3f,
    // The hazmat zombie's walk clip: 1.4 m in 1.333 s, a little more with its stride.
    .walkClipSpeed = 1.4f / 1.333f * 1.1f,
    .reach = 4.0f * kLegacyUnit,
};

// The manor's dogs (ADR-0149): a hound 0.72 m at the shoulder, faster than the investigator runs (4.3 m/s), weaker
// than the dead. The wolf's clips (Quaternius) cover about 1 m a walk and 2.4 m a gallop.
constexpr Breed kDog{
    .radius = 0.4f,
    .height = 0.9f,
    .eye = 0.62f,
    .walkSpeed = 1.5f,
    .runSpeed = 5.5f,
    .walkClipSpeed = 1.0f / 1.07f,
    .runClipSpeed = 2.4f / 0.57f,
    .turnSpeed = glm::radians(360.0f),
    .reach = 1.1f,
    .damage = 10,
    .swing = 0.9f,
    .strikeAt = 0.45f,
    .health = 30,
    .leapRange = 4.0f,
    .leapSpeed = 6.5f,
    .leapTime = 0.93f,
    .leapBiteAt = 0.6f,
    .leapRest = 2.5f,
    .cunning = false,
    .voicePitch = 1.7f,
    .cry = "caption.dog_snarl",
    .groan = "caption.dog_growl",
};

} // namespace

const Breed& BreedOf(std::string_view creature) {
    return creature == "dog" ? kDog : kDead;
}

float LeapPush(const Breed& breed, float share) {
    if (breed.leapTime <= 0.0f) {
        return 0.0f;
    }
    // It springs at a fifth of the leap and lands at seven tenths.
    return share >= 0.2f && share <= 0.7f ? 1.0f : 0.0f;
}

} // namespace sandbox
