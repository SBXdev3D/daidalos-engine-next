// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Things that go between places and carry what is on them (ADR-0218): lifts, platforms, bridges, sliding walls.
namespace daidalos::scene {

/// ECS component: where a Mover is on its way. Its way is a line through its stops, in meters from the first.
struct MoverState {
    /// Where the level puts it: its stop 0.
    math::Transform home;
    float along = 0.0f;
    /// Meters per second, towards the last stop or, below 0, back.
    float speed = 0.0f;
    /// The stop it goes to; none while it stands.
    std::optional<std::uint32_t> to;
    /// Stopped where it is by a cue, until it is sent somewhere.
    bool halted = false;
    /// Something is in its way: it waits, and then goes back to the stop behind it.
    bool blocked = false;
    /// Seconds it has waited, at a stop or for what is in its way.
    float waited = 0.0f;
    /// Kept at the stop it stands at, wherever it is sent, until this is let go: a lift whose doors are open.
    bool held = false;
    /// A cycling mover's way: back to the first stop.
    bool back = false;
};

/// What a mover did, for the game (Scene::TakeMoverEvents).
struct MoverEvent {
    enum class Kind : std::uint8_t {
        Left,    // It left this stop.
        Arrived, // It is at this stop, and stands.
        Blocked, // Something with no room to give way stopped it on its way to this stop.
    };
    Kind kind = Kind::Left;
    ecs::Entity mover;
    std::uint32_t stop = 0;
};

/// ECS component: triangles that a mover carries, solid as the level's are (AddCarriedMesh): their body is the
/// entity's KinematicBody. Kept for what a game makes of them, as their place in the acoustic scene.
struct CarriedMesh {
    /// In the entity's frame.
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    std::string surface;
};

/// ECS component: a movable acoustic mesh (audio::SoundWorld::AddMovableAcousticMesh) that the scene keeps where its
/// entity is.
struct MovingAcoustics {
    std::size_t mesh = 0;
    glm::mat4 placed{1.0f};
};

/// ECS component: where a fixed step took an entity, and from where. It is drawn between the two, as the camera is;
/// its LocalTransform stays where the step left it.
struct BetweenSteps {
    math::Transform before;
    math::Transform after;
};

/// Where an entity is in the world, from its own and its parents' local transforms, which are current even before the
/// transforms are propagated. Scales that differ along the axes of a turned child are only near.
[[nodiscard]] math::Transform WorldPose(const ecs::World& world, ecs::Entity entity);

/// How many stops it has: where the level puts it, and those it gives.
[[nodiscard]] std::uint32_t StopCount(const Mover& mover);
/// How far along its way each stop is. A turn counts as a meter a radian, where it is longer than the way.
[[nodiscard]] std::vector<float> StopsAlong(const Mover& mover);
/// Where it stands so far along its way, in its parent's frame.
[[nodiscard]] math::Transform MoverAt(const Mover& mover, const math::Transform& home, float along);

/// The stop it stands at, or none: it is on its way, or stands between two.
[[nodiscard]] std::optional<std::uint32_t> StopStoodAt(const Mover& mover, const MoverState& state);

/// Makes an entity a mover that stands where it is.
void AddMover(ecs::World& world, ecs::Entity entity, const Mover& mover);
/// The box around the bodies it carries, along the world's axes: its lowest and highest corners. None without one.
[[nodiscard]] std::optional<std::pair<glm::vec3, glm::vec3>>
CarriedBounds(const ecs::World& world, const physics::PhysicsWorld& physics, ecs::Entity mover);
/// The nearest mover at or above an entity, which carries it; or none.
[[nodiscard]] ecs::Entity MoverOf(const ecs::World& world, ecs::Entity entity);
/// Sends it to a stop, from wherever it is. False if it is no mover or has no such stop.
bool SendMover(ecs::World& world, ecs::Entity entity, std::uint32_t stop);
/// Stops it where it is, as gently as at a stop, until it is sent somewhere. False if it is no mover.
bool HaltMover(ecs::World& world, ecs::Entity entity);
/// Puts it somewhere on its way at once, standing, and what it carries with it: a loaded game's.
void PlaceMover(ecs::World& world, ecs::Entity entity, float along);

/// Triangles of an entity under a mover, solid and carried with it. Positions are in the entity's frame.
core::Result<void> AddCarriedMesh(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity entity,
                                  std::span<const glm::vec3> positions, std::span<const std::uint32_t> indices,
                                  std::string_view surface);

/// Moves every mover by a fixed step, unless what is in its way has no room (physics::PhysicsWorld::Crushed), and adds
/// what they did to events.
void UpdateMovers(ecs::World& world, const physics::PhysicsWorld& physics, float step, std::vector<MoverEvent>& events);

} // namespace daidalos::scene
