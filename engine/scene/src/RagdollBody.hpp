// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Animation.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Ragdolls.hpp>

#include <glm/mat4x4.hpp>

#include <cstddef>
#include <vector>

namespace daidalos::scene {

/// A matrix's translation, rotation and scale, for matrices without shear.
[[nodiscard]] math::Transform Decompose(const glm::mat4& matrix);

/// The world matrix of an entity, from the local transforms of it and its ancestors: world transforms may be a
/// frame old.
[[nodiscard]] glm::mat4 WorldOf(const ecs::World& world, ecs::Entity entity);

[[nodiscard]] physics::RagdollPartPose PoseOf(const glm::mat4& world);

/// Lists the nodes of the Animator's model, parents before children, with the index of each one's parent in the list or
/// -1, and returns the index of each in the Animator's targets. The same model gives the same order.
std::vector<std::size_t> OrderNodes(const ecs::World& world, const animation::Animator& animator,
                                    std::vector<ecs::Entity>& nodes, std::vector<int>& parents);

/// A model's body as the physics takes it: what a corpse falls with (ADR-0130), and what reacts in one that lives
/// (ADR-0221).
struct RagdollBody {
    std::vector<ecs::Entity> nodes;
    std::vector<int> parents;
    /// For each node, its index among the Animator's targets.
    std::vector<std::size_t> order;
    /// For each part, its node, and the scale its bone has.
    std::vector<std::size_t> partNodes;
    std::vector<glm::vec3> scales;
    physics::RagdollDesc desc;
    std::vector<physics::RagdollPartPose> rest;
    std::vector<physics::RagdollPartPose> pose;
};

/// A file's parts on a model, in the pose its bones have now. Fails with NotFound for a bone the model lacks, and with
/// InvalidArgument for parts out of order.
[[nodiscard]] core::Result<RagdollBody> MakeRagdollBody(const ecs::World& world, const animation::Animator& animator,
                                                        ecs::Entity model, const RagdollFile& file);

} // namespace daidalos::scene
