// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/scene/Scene.hpp>

#include <glm/vec3.hpp>

#include <array>
#include <optional>
#include <span>

#include "Carrier.hpp"

// Something too heavy to carry (ADR-0239), such as a bookcase before a door: leant on with both hands while the action
// button is held, it slides one way along the floor, once, and stays there.
namespace game {

/// On a level entity tagged "heavy", which slides along its own X by as many meters as its "slide" tag says.
struct HeavyThing {
    /// Where it stood, the way it goes, and how far, in meters.
    glm::vec3 from{0.0f};
    glm::vec3 way{1.0f, 0.0f, 0.0f};
    float slides = 1.0f;
    /// How far it has gone.
    float moved = 0.0f;
    /// Its box about its place, along its way, up, and across it.
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};
    /// What it is made of is heard as it scrapes along.
    daidalos::audio::VoiceHandle scrape;
    float loud = 0.0f;
    /// What the dead walk around, and how far it had gone when it was put there.
    std::optional<daidalos::navigation::NavObstacleId> obstacle;
    float obstacleAt = 0.0f;

    [[nodiscard]] bool Done() const { return moved >= slides; }
};

/// Seconds from the button to the first give: by then a weapon is put away and both hands are on it.
inline constexpr float kHeavyGivesAfter = 0.75f;
/// Meters a second at its fastest.
inline constexpr float kHeavyFastest = 0.38f;

/// Where the feet are of who pushes it, behind it, as near their own as its breadth allows.
[[nodiscard]] glm::vec3 StandsBehind(const HeavyThing& thing, const glm::vec3& feet);
/// Whether someone there who faces that way can put their hands on it to push: behind it, close, and facing its way.
[[nodiscard]] bool CanPush(const HeavyThing& thing, const glm::vec3& feet, const glm::vec3& look);
/// Where the left and the right palm go, for feet there.
[[nodiscard]] std::array<glm::vec3, 2> PalmsOn(const HeavyThing& thing, const glm::vec3& feet);
/// How fast it goes, in meters a second, so long after the first give: a step at a time.
[[nodiscard]] float HeavySpeed(float seconds);

/// The step of what is pushed, before the doors': it goes where they push it, their feet are taken along
/// (Carrier::taken), and it stops at whom it would run into, standing.
void UpdateHeavyThings(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, Carrier& carrier,
                       std::span<const glm::vec3> standing, float step);

/// Puts one where a saved game had it.
void SetMoved(daidalos::ecs::World& world, daidalos::ecs::Entity entity, HeavyThing& thing, float moved);

} // namespace game
