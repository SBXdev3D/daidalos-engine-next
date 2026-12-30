// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Footwork.hpp>
#include <daidalos/ecs/World.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <span>
#include <string_view>
#include <vector>

namespace daidalos::scene {

/// A model's nodes whose names begin so move with its hair, and no clip or ragdoll moves them (ADR-0231).
inline constexpr std::string_view kHairNode = "hair_";
/// Those that begin so are balls that hair stays out of: each where its node is, as wide as its scale.
inline constexpr std::string_view kHairBall = "hair_ball_";

/// ECS component on the root of a model whose hair hangs and swings (ADR-0231), whatever moves the model: its clips, a
/// ragdoll, or a hand that threw it.
struct Hair {
    /// Bones one under the other, from a node that holds them down to a tip. Each points at the next.
    struct Chain {
        std::size_t holder = 0;
        std::vector<ecs::Entity> nodes;
        /// Where each node is under the one above it, at rest.
        std::vector<glm::vec3> offsets;
        /// For each node, how near the middle of each ball it may come: as near as it was at rest, at least.
        std::vector<std::vector<float>> reaches;
        std::vector<glm::vec3> points;
        std::vector<glm::vec3> velocities;
    };
    struct Ball {
        std::size_t holder = 0;
        glm::vec3 middle{0.0f};
        float radius = 0.0f;
    };
    /// The nodes that carry chains and balls, and where they were when the hair last moved.
    std::vector<ecs::Entity> holders;
    std::vector<glm::mat4> placed;
    std::vector<Chain> chains;
    std::vector<Ball> balls;
    /// Seconds nothing of it has moved: after a while it is left alone until what holds it moves.
    float still = 0.0f;
};

/// Adds a Hair to a model in its rest pose, if any of its nodes are hair's. Nodes come after those above them.
void AddHair(ecs::World& world, ecs::Entity model, std::span<const ecs::Entity> nodes);

/// What a cut leaves of a model's hair, the head taken off: the head keeps it, and the body it lay on is not there.
void KeepHairOfHead(ecs::World& world, ecs::Entity model);

/// Moves all hair by a frame's seconds and turns its bones, once everything else is where it is drawn and before the
/// world transforms are computed. The probe finds the floor.
void MoveHair(ecs::World& world, float delta, const animation::GroundProbe& probe = {});

} // namespace daidalos::scene
