// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <optional>

// Ladders that a level places, and who climbs them (ADR-0220). How a body climbs is animation::Climb's.
namespace daidalos::scene {

/// A ladder where its entity is in the world.
[[nodiscard]] animation::LadderLine LadderInWorld(const Ladder& ladder, const glm::mat4& entityToWorld);

/// Whether a body of this height has room to stand somewhere: a floor under it, and nothing over it.
[[nodiscard]] bool RoomToStand(const physics::PhysicsWorld& physics, const glm::vec3& feet, float height,
                               physics::BodyId ignore = {});

/// An end of a ladder one can get on at.
struct LadderEnd {
    ecs::Entity ladder;
    animation::Climb::End end = animation::Climb::End::Bottom;
};
/// The nearest end of a ladder a body standing here can get on at: at its foot facing it, or on the floor at its top.
[[nodiscard]] std::optional<LadderEnd> LadderInReach(ecs::World& world, const animation::Standing& standing);

/// ECS component on a body that climbs a ladder: its own entity, which the climb moves until it is off. The game sets
/// what it wants, takes its contacts for their sounds, and removes this once the climb is Done.
struct Climber {
    ecs::Entity ladder;
    animation::Climb climb;
    /// Meters a second it climbs, up or, below 0, down.
    float wanted = 0.0f;
    /// The entity whose Animator the climb poses, or none: a body that is not drawn, as one whose eyes the view is.
    ecs::Entity model;
    /// Its character in the physics world, if any, which goes with it.
    physics::CharacterHandle character;
    /// Whether the climb moves the entity. A game whose entity is not at the body's feet places it itself.
    bool places = true;
};

/// Has an entity climb, from where it stands: its model's Animator needs SetClimber. Without a model it is a grown
/// body's climb, which poses nothing. False, and nothing changed, when the model lacks one or the ladder is none.
bool StartClimbing(ecs::World& world, ecs::Entity entity, ecs::Entity model, const LadderEnd& at,
                   const animation::Standing& standing, physics::CharacterHandle character = {});

/// Moves every Climber on, stopping those with something over them, and poses their bodies. Before UpdateAnimators.
void UpdateClimbers(ecs::World& world, physics::PhysicsWorld& physics, float delta);

} // namespace daidalos::scene
