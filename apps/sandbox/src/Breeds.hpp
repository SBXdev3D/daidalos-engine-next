// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <string_view>

namespace sandbox {

/// What kind of creature a zombie is (ADR-0149): its body, its pace and how it attacks. The house's dead walk and
/// strike; its dogs gallop, leap and bite, and hunt in packs.
struct Breed {
    /// Its capsule, and where its eyes are, in metres.
    float radius = 0.3f;
    float height = 1.6f;
    float eye = 1.45f;
    /// Metres a second: walking, and running while it chases (none: it walks).
    float walkSpeed = 1.3f;
    float runSpeed = 0.0f;
    /// Metres a second its walk and run clips cover at their own rate.
    float walkClipSpeed = 1.155f;
    float runClipSpeed = 1.0f;
    /// Radians a second it turns.
    float turnSpeed = 3.14159265f;
    /// Metres from the player its strike reaches, the damage it does, how long a strike takes, and when in it the
    /// blow lands (a share of it).
    float reach = 1.4f;
    int damage = 12;
    float swing = 1.5f;
    float strikeAt = 0.55f;
    int health = 50;
    /// A leap at the player from this far (none: it does not leap): how fast it flies, how long the leap takes, when
    /// its bite lands, and how long before it leaps again.
    float leapRange = 0.0f;
    float leapSpeed = 0.0f;
    float leapTime = 0.0f;
    float leapBiteAt = 0.6f;
    float leapRest = 0.0f;
    /// Whether it stalks, waits in ambush and hides when hurt, as the dead do; dogs only hunt.
    bool cunning = true;
    /// The pitch its cries are played at, and their caption.
    float voicePitch = 1.0f;
    std::string_view cry = "caption.zombie_scream";
    std::string_view groan = "caption.zombie_groan";
};

/// The breed a level's "creature" tag names: "dog", or the dead for anything else.
[[nodiscard]] const Breed& BreedOf(std::string_view creature);

/// From 0 to 1: how much of its leap speed a breed has a share of the way through its leap. It springs, flies, and
/// lands.
[[nodiscard]] float LeapPush(const Breed& breed, float share);

} // namespace sandbox
