// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Ragdolls.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::scene {

// A body that lives and is moved by the physics in part (ADR-0221). Its clips go on; over them, the parts above its
// hips are a ragdoll whose joints hold the pose the clips give. A blow bends it where it lands and the joints take it
// back, and a limb that no longer obeys hangs from it.

/// How a body reacts.
struct ReactionOptions {
    /// The bones from which the body gives, with all below them; the others keep to the clips: its legs carry it.
    /// Without any, the heaviest of what its first part holds: its back, with its head and arms.
    std::vector<std::string> gives;
    /// Newton-metres at each joint at most, and how fast the joints bring the body back, in turns a second.
    float strength = 220.0f;
    float frequency = 3.0f;
    /// Seconds a blow is seen, the last of which give the body back to its clips.
    float seconds = 0.9f;
    float fades = 0.4f;
    /// How weak the part a blow lands on is at first, and the seconds it takes to be itself again.
    float hurt = 0.9f;
    float heals = 0.5f;
    /// Kilogram-metres a second at most that a blow gives: what a light arm takes without whirling.
    float most = 26.0f;
};

/// ECS component on the root of a model with an Animator, while the physics has a part in how it moves.
struct Reaction {
    physics::RagdollHandle handle;
    ReactionOptions options;
    /// For each part, its node among the Animator's targets, and the part above it.
    std::vector<std::uint32_t> nodes;
    std::vector<int> parents;
    /// Whether it gives to a blow, whether it hangs, whether the physics holds it now, and the seconds of its weakness
    /// left.
    std::vector<std::uint8_t> gives;
    std::vector<std::uint8_t> hangs;
    std::vector<std::uint8_t> held;
    std::vector<float> hurt;
    /// How each part was turned against the one above it, after the last two steps.
    std::vector<glm::quat> before;
    std::vector<glm::quat> now;
    /// Where the body is simulated: beside the world, where the model stood when it began, turned as the model is.
    glm::vec3 place{0.0f};
    float left = 0.0f;
};

/// A blow on a living body, at a point in the world: the nearest part that gives takes the impulse, and is weak for a
/// moment. A blow lower down, on a leg, throws what is above it the other way. Fails as StartRagdoll does.
core::Result<void> Strike(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model, const RagdollFile& file,
                          const glm::vec3& point, const glm::vec3& impulse, const ReactionOptions& options = {});

/// Lets the part that moves a bone, and those below it, hang from now on, whatever the clips play. Fails as
/// StartRagdoll does, and with NotFound for a bone no part moves.
core::Result<void> LetHang(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                           const RagdollFile& file, std::string_view bone, const ReactionOptions& options = {});

/// Gives the whole body back to its clips at once, and its parts back to the physics world.
void StopReacting(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model);

/// Before a physics step: the joints turn toward the pose the clips had when they were last drawn. After it: how the
/// parts are turned is read, and the bodies that are over it are let go.
void DriveReactions(ecs::World& world, physics::PhysicsWorld& physics, float step);
void ReadReactions(ecs::World& world, physics::PhysicsWorld& physics, float step);

/// On each frame, before UpdateAnimators: turns the bones between the last two steps.
void ShowReactions(ecs::World& world, float alpha);

} // namespace daidalos::scene
