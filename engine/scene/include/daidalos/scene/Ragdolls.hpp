// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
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

/// A ragdoll's description, as a .ragdoll.json file next to its model holds it (ADR-0130). The first part is the root
/// (the hips); each other part's parent is the part of its nearest ancestor bone, which must come before it.
struct RagdollFile {
    std::vector<RagdollFilePart> parts;
    /// Kilograms, shared between the parts.
    float mass = 70.0f;
    physics::BodyMaterial material{0.8f, 0.0f, 0.1f, 0.6f};
};

/// Reads a .ragdoll.json file. What is wrong is an error that names the file, the part and the field.
[[nodiscard]] core::Result<RagdollFile> ParseRagdoll(std::string_view json, std::string_view name = "ragdoll");

/// ECS component on the root of a model whose bones a ragdoll moves (ADR-0130). It has no Animator any more.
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
    [[nodiscard]] bool IsFrozen() const { return handle.IsNull(); }
};

/// A ragdoll freezes once all of it sleeps, or after this long at the most (ADR-0130).
inline constexpr float kRagdollLongestFall = 10.0f;

/// Turns a model whose root has an Animator into a ragdoll in the pose its bones have now (ADR-0130), every part
/// moving at velocity: the Animator goes, and a Ragdoll comes. Fails with NotFound for a bone the model lacks, and
/// with InvalidArgument for a model without an Animator, for parts out of order or for shapes the physics refuses.
core::Result<void> StartRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                                const RagdollFile& file, const glm::vec3& velocity = {});

/// After each physics step: puts the bones where their parts are, and freezes the ragdolls that have come to rest
/// or fallen for kRagdollLongestFall.
void UpdateRagdolls(ecs::World& world, physics::PhysicsWorld& physics, float step);

/// Takes a model's ragdoll out of the physics if it has one that has not frozen, which freezes it where it is:
/// before the entity is destroyed.
void FreezeRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model);

} // namespace daidalos::scene
