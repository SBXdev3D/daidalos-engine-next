// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Animation.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::scene {

/// A part of a .ragdoll.json file (ADR-0130): the bone it moves, its shape and its joint to the part above it.
/// Lengths are meters in the model's own frame, at its scale of 1, along the bone's axes; angles are radians here,
/// degrees in the file.
struct RagdollFilePart {
    /// The name of the bone's node in the model.
    std::string bone;
    physics::BodyShape shape;
    /// Its share of the whole body's mass; the shares need not add up to 1.
    float mass = 0.1f;
    physics::RagdollJointKind joint = physics::RagdollJointKind::SwingTwist;
    glm::vec3 jointPosition{0.0f};
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
    glm::vec3 across{1.0f, 0.0f, 0.0f};
    glm::vec2 swing{0.5f, 0.5f};
    float lowest = -0.5f;
    float highest = 0.5f;
    /// Newton-meters.
    float friction = 0.0f;
};

/// How a ragdoll falls at first (ADR-0131): its joints' motors pull it toward a clip of its model, played from the
/// start, for a while, then let go.
struct RagdollDrive {
    std::string clip;
    float seconds = 0.3f;
    /// Newton-meters at each joint at most.
    float strength = 200.0f;
};

/// A ragdoll's description, as a .ragdoll.json file next to its model holds it (ADR-0130). The first part is the root
/// (the hips); each other part's parent is the part of its nearest ancestor bone, which must come before it.
struct RagdollFile {
    std::vector<RagdollFilePart> parts;
    /// Kilograms, shared between the parts.
    float mass = 70.0f;
    physics::BodyMaterial material{0.8f, 0.0f, 0.1f, 0.6f};
    /// What it sounds like when it hits (kBodySurfaces, ADR-0131).
    std::string surface = "flesh";
    /// How it falls at first; limp without one.
    std::optional<RagdollDrive> drive;
};

/// Reads a .ragdoll.json file. What is wrong is an error that names the file, the part and the field.
[[nodiscard]] core::Result<RagdollFile> ParseRagdoll(std::string_view json, std::string_view name = "ragdoll");

/// ECS component on the root of a model whose bones a ragdoll moves (ADR-0130). It has no Animator meanwhile.
struct Ragdoll {
    /// No ragdoll once it has frozen: its bones keep their last pose, and nothing moves them again.
    physics::RagdollHandle handle;
    /// The entities of the model's nodes, parents before children, and the index of each one's parent in this
    /// list, or -1 for those right under the root.
    std::vector<ecs::Entity> nodes;
    std::vector<int> parents;
    /// For each part, its node, and the scale its bone had in the world when it started.
    std::vector<std::size_t> partNodes;
    std::vector<glm::vec3> scales;
    /// Seconds since it started.
    float age = 0.0f;
    /// What its parts sound like when they hit (ADR-0131).
    std::string surface = "flesh";
    /// While a clip drives it (RagdollDrive): the model's clips, the clip, the seconds left, the strength, and for
    /// each node its index among the clip's targets, and its local transform when it fell.
    std::shared_ptr<const animation::ClipSet> clips;
    std::size_t driveClip = 0;
    float driveLeft = 0.0f;
    float driveStrength = 0.0f;
    std::vector<std::size_t> targetOf;
    std::vector<math::Transform> fellPose;
    /// The model's Animator, as it was when it fell, for one that gets up again (ADR-0221).
    std::optional<animation::Animator> animator;
    [[nodiscard]] bool IsFrozen() const { return handle.IsNull(); }
};

/// A ragdoll freezes once all of it sleeps, or after this long at the most (ADR-0130).
inline constexpr float kRagdollLongestFall = 10.0f;

/// Turns a model whose root has an Animator into a ragdoll in the pose its bones have now (ADR-0130), every part
/// moving at velocity, falling as drive says or else as the file does: the Animator goes, and a Ragdoll comes. Fails
/// with NotFound for a bone the model lacks, and with InvalidArgument for a model without an Animator, for parts out of
/// order or for shapes the physics refuses.
core::Result<void> StartRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                                const RagdollFile& file, const glm::vec3& velocity = {},
                                const RagdollDrive* drive = nullptr);

/// After each physics step: puts the bones where their parts are, and freezes the ragdolls that have come to rest
/// or fallen for kRagdollLongestFall.
void UpdateRagdolls(ecs::World& world, physics::PhysicsWorld& physics, float step);

/// The local transforms of a ragdoll's bones, in the order of Ragdoll::nodes, for a saved game (ADR-0131).
[[nodiscard]] std::vector<math::Transform> RagdollBones(const ecs::World& world, ecs::Entity model);

/// Lays a model with an Animator down as a frozen ragdoll whose bones have these local positions and rotations, in
/// the order RagdollBones gave them for the same model: a corpse from a saved game. Scales stay the model's own.
/// The Animator goes. Fails with
/// InvalidArgument for a model without an Animator or for a pose of another skeleton.
core::Result<void> LayRagdoll(ecs::World& world, ecs::Entity model, std::span<const math::Transform> bones);

/// Takes a model's ragdoll out of the physics if it has one that has not frozen, which freezes it where it is:
/// before the entity is destroyed.
void FreezeRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model);

/// How a body that lies can get up (ADR-0221).
struct WayUp {
    std::string clip;
    /// Where its model must stand, in the world, for the clip to begin where the body lies: turned about up only.
    math::Transform place;
    /// How far its bones lie from the clip's first pose, in metres, on average.
    float error = 0.0f;
};
/// Of these clips, the one whose first pose is nearest to how the ragdoll lies: on its back or on its front. Nothing
/// for a model without a ragdoll or without the clips.
[[nodiscard]] std::optional<WayUp> FindWayUp(const ecs::World& world, ecs::Entity model,
                                             std::span<const std::string_view> clips);

/// Gives a ragdoll back to its Animator, whose bones go from where they lie to what it plays over seconds. place is
/// where the model will stand, in the world: the caller puts it there on the same step, and plays the clip. Fails with
/// InvalidArgument for a model that is no ragdoll.
core::Result<void> RaiseRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                                const math::Transform& place, float seconds);

} // namespace daidalos::scene
