// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <optional>

// Floors that creak (ADR-0213): boards that give under someone who walks over them, unless they go slowly.
namespace game {

/// The recorded creaks, which every game has: Shared/Sounds/Surfaces/creak_wood_1.wav and on.
inline constexpr int kCreakSounds = 5;

/// Loose boards of a floor: an entity tagged "creak", whose place, turn and scale are the box the feet are in when they
/// stand on them, as a unit cube scaled.
struct CreakingFloor {
    /// From the level to the box, a unit cube about its middle.
    glm::mat4 toBox{1.0f};
    /// The box's size, in meters.
    glm::vec3 size{1.0f};
    /// They gave under the feet that are on them, and stay quiet until these have left.
    bool given = false;
};

[[nodiscard]] CreakingFloor MakeCreakingFloor(const glm::mat4& box);

/// Whether feet are on the boards, or within a margin of them, in meters.
[[nodiscard]] bool IsOn(const CreakingFloor& floor, const glm::vec3& feet, float margin = 0.0f);

/// How someone goes, in meters a second: now, and at their own walk and run.
struct Pace {
    float speed = 0.0f;
    float walk = 1.0f;
    float run = 2.0f;
    bool crouching = false;
};

/// How hard boards give under a pace: from 0 at a walk to 1 at a run, or none for who goes slowly or crouches.
[[nodiscard]] std::optional<float> CreakOf(const Pace& pace);

/// A creak: how loud it plays, and how far it is heard by those who listen, in meters.
struct Creak {
    float volume = 1.0f;
    float reach = 0.0f;
};

/// The boards under someone's feet, each fixed step they are on the ground: a creak as boards give, once for each time
/// these are walked over. Slowing down on boards after they gave changes nothing, and speeding up on them before makes
/// them give.
[[nodiscard]] std::optional<Creak> WalkOverFloors(daidalos::ecs::World& world, const glm::vec3& feet, const Pace& pace);

} // namespace game
