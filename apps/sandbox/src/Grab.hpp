// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/ecs/World.hpp>

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>

namespace sandbox {

/// How far someone held has shaken free (ADR-0222): by pushing against the side they are thrown to, which throws them
/// to the other (ADR-0238), by pressing anything fast, or, for who asks for it, by holding one button.
struct Struggle {
    /// From 0 to 1: free.
    float free = 0.0f;
    /// The side they are thrown to: -1 or 1. A push to the other one counts.
    int thrown = -1;
    /// The side pushed to now, so that one held is one push.
    int side = 0;
    /// Seconds since they last did anything against it.
    float idle = 0.0f;
};

/// What a step of shaking did.
enum class Shaken : std::uint8_t {
    Nothing,
    /// A push against it: they are thrown to the other side now.
    Push,
    /// Anything else pressed, or a push the way they are thrown: it helps, a little less.
    Press,
};

/// A push to a side, -1, 1, or 0 for none now, or another button pressed on this step. Each takes them some of the way,
/// and it is lost as time passes: they are free at 1.
Shaken Shake(Struggle& struggle, int side, bool pressed, float seconds);
/// The same, by a button held. Slower than who alternates fast, as fast as who does it at ease.
bool ShakeByHolding(Struggle& struggle, bool held, float seconds);

/// Seconds held before the first bite, and between two; how many it takes before it lets go by itself.
inline constexpr float kFirstBite = 1.1f;
inline constexpr float kNextBite = 1.2f;
inline constexpr int kMostBites = 3;
/// Seconds of doing nothing before the screen says how to shake it off (ADR-0238).
inline constexpr float kTellsAfter = 2.0f;
/// Whether it does: only to who does nothing, and never to who has shaken one off before.
[[nodiscard]] bool TellsHow(const Struggle& struggle, bool knows);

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
    /// How far its head is forced back now, from 1 at a push down to 0 (ADR-0238), and the seconds until her effort is
    /// heard again.
    float forced = 0.0f;
    float strainRest = 0.0f;
    /// The foot it holds from under a ladder (ADR-0243), and where her ankle is; nothing for one that stands before
    /// her.
    std::optional<daidalos::animation::Limb> foot;
    glm::vec3 ankle{0.0f};
};

/// How high over its feet one of the dead reaches for an ankle, from and to, and how far before it.
inline constexpr float kAnkleLowest = 0.3f;
inline constexpr float kAnkleHighest = 1.75f;
inline constexpr float kAnkleReach = 1.15f;
/// Whether an ankle is where the arms of one that stands there, and faces that way, get to.
[[nodiscard]] bool ReachesAnkle(const glm::vec3& ankle, const glm::vec3& feet, float yaw);
/// How far the foot held is off its rung: pulled down and out, and kicking as she pushes.
[[nodiscard]] glm::vec3 AnklePulled(const Grab& grab, const glm::vec3& towards);
/// Her ankle, over the foot that is held.
[[nodiscard]] glm::vec3 AnkleOf(const daidalos::animation::Climb& climb, daidalos::animation::Limb foot);

} // namespace sandbox
