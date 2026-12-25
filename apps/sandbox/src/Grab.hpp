// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>

#include <glm/vec3.hpp>

namespace sandbox {

/// How far someone held has shaken free (ADR-0222): by pushing left and right in turn, or, for who asks for it, by
/// holding one button.
struct Struggle {
    /// From 0 to 1: free.
    float free = 0.0f;
    /// The side pushed last: -1 or 1, or 0 for none yet.
    int side = 0;
};

/// A push to a side: -1, 1, or 0 for none now. The same side again does nothing; each other one takes them some of
/// the way, and it is lost as time passes. Whether they are free.
bool Shake(Struggle& struggle, int side, float seconds);
/// The same, by a button held. Slower than who alternates fast, as fast as who does it at ease.
bool ShakeByHolding(Struggle& struggle, bool held, float seconds);

/// Seconds held before the first bite, and between two; how many it takes before it lets go by itself.
inline constexpr float kFirstBite = 1.1f;
inline constexpr float kNextBite = 1.2f;
inline constexpr int kMostBites = 3;
/// Seconds held before what frees her at once is used: long enough to see that she is held.
inline constexpr float kDefends = 0.4f;

/// The bites that fall due between two times held.
[[nodiscard]] int BitesBetween(float before, float after);

/// Who holds the player, on the player, while something does.
struct Grab {
    daidalos::ecs::Entity by;
    /// Its head, or nothing for a body without one, and where its face is.
    daidalos::ecs::Entity head;
    glm::vec3 face{0.0f};
    float held = 0.0f;
    int bites = 0;
    Struggle struggle;
};

} // namespace sandbox
