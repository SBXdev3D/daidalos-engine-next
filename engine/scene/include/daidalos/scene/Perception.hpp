// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace daidalos::scene {

/// What AI senses (ADR-0070). A sound something made: where, and how far it carries with nothing in its way, in meters.
struct Noise {
    glm::vec3 position{0.0f};
    float reach = 10.0f;
    ecs::Entity maker;
    /// Seconds it has been heard for; the scene forgets it after kNoiseMemory.
    float age = 0.0f;
    /// Its number in the scene, by which a listener knows that it judged it already. The scene gives it; 0 is none.
    std::uint64_t number = 0;
};
/// Seconds a noise stays in the scene, so that AI that thinks on fixed steps does not miss it.
inline constexpr float kNoiseMemory = 0.25f;

/// Lux at a point from the world's lights as they shine now (LightState), each shadowed by one ray against
/// the physics world if one is given; skip is a light left out, as the flashlight in a player's own hand, and
/// ignore a body the rays leave out, as the player's own when the point is in it (ADR-0149).
/// An estimate of what the renderer shows: no bounced light, no profiles or cookies.
[[nodiscard]] float Illuminance(ecs::World& world, const physics::PhysicsWorld* physics, const glm::vec3& point,
                                ecs::Entity skip = {}, physics::BodyId ignore = {});
/// How visible lux make something, from 0 in the dark to 1 in plain light: lit lux and more, 100 unless a level is
/// lit, and exposed, otherwise.
[[nodiscard]] float Exposure(float lux, float lit = 100.0f);

/// What a body is made of, for the sounds that go through it (ADR-0065); a generic wall where none is given.
using SoundMaterials = std::function<audio::AcousticMaterial(physics::BodyId)>;
/// How loud a sound still is behind a material, to an ear: 1 as with nothing there, 0 not at all. What a wall lets
/// through is measured in pressure, and an ear hears less of a difference than that: its square root.
[[nodiscard]] float LoudnessThrough(const audio::AcousticMaterial& material);
/// The same behind all that stands between two points. Things nearer to each other than a wall's thickness, as its
/// boards, its paper and what leans on it, count as one. With onlyDoors, the level itself is left out.
[[nodiscard]] float LoudnessBetween(const physics::PhysicsWorld& physics, const glm::vec3& from, const glm::vec3& to,
                                    const SoundMaterials& materials, bool onlyDoors = false);

/// What sounds go through, for those that listen. Without physics or without a mesh, the ways it knows are left out;
/// with neither, sounds meet nothing.
struct SoundSpace {
    const physics::PhysicsWorld* physics = nullptr;
    const navigation::NavMesh* mesh = nullptr;
    SoundMaterials materials;
};
/// Whether a listener, its feet given, hears a noise (ADR-0211), by the best of three ways: straight, through all that
/// stands between; round, through open doors; and round through the shut ones. What it goes through shortens its reach.
[[nodiscard]] bool Hears(const SoundSpace& space, const glm::vec3& listener, const Noise& noise);

/// Picks among actions by their scores (ADR-0070), the way utility AI does: the highest wins, but the action
/// already chosen keeps a bonus, so that close scores do not flip it every frame.
class UtilityChooser {
public:
    explicit UtilityChooser(float momentum = 0.1f) : m_momentum(momentum) {}
    /// The index of the action chosen, which becomes the current one.
    std::size_t Choose(std::span<const float> scores);
    [[nodiscard]] std::size_t Current() const { return m_current; }

private:
    float m_momentum;
    std::size_t m_current = 0;
};

} // namespace daidalos::scene
