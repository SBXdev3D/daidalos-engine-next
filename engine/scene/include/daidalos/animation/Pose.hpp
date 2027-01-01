// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/math/Transform.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What the Animator does to a pose, as functions of poses (ADR-0142): blend spaces, masks, additive layers, root
// motion, clip events, two-bone IK and a look-at. A pose holds one local transform per node of a model; parents hold
// each node's parent, or -1 for a root, parents before their children.

namespace daidalos::animation {

inline constexpr std::int32_t kNoParent = -1;

/// Each node's transform in the model's space, from the local ones.
void ModelSpace(std::span<const math::Transform> local, std::span<const std::int32_t> parents,
                std::span<glm::mat4> model);

/// A clip placed in a blend space: at a speed along x (1D), or at a velocity, sideways x and forward y (2D).
struct BlendPoint {
    std::size_t clip = 0;
    glm::vec2 position{0.0f};
};

/// Clips placed in a space of one or two parameters (ADR-0142), as walking at any speed and in any direction. A
/// space whose points all have the same y is 1D. A 2D space is cut into triangles once, when it is made.
struct BlendSpace {
    std::vector<BlendPoint> points;
    /// The Delaunay triangles of a 2D space, by their points.
    std::vector<std::array<std::uint32_t, 3>> triangles;
    [[nodiscard]] bool OneDimensional() const { return triangles.empty(); }
};

/// Makes a blend space of its points, finding the triangles of a 2D one.
[[nodiscard]] BlendSpace MakeBlendSpace(std::vector<BlendPoint> points);

struct BlendWeight {
    std::size_t point = 0;
    float weight = 0.0f;
};

/// The weights of a space's points at a parameter, which add up to 1. 1D: between the two points around it,
/// clamped at the ends. 2D: barycentric in the triangle holding it, or on the nearest outer edge when outside.
[[nodiscard]] std::vector<BlendWeight> BlendWeights(const BlendSpace& space, glm::vec2 at);

/// Blends b into a, node by node: a weight per node (a mask, multiplied by weight), 0 keeping a.
void BlendInto(std::span<math::Transform> a, std::span<const math::Transform> b, std::span<const float> mask,
               float weight);

/// Adds b's difference from reference onto a, node by node, as much as the mask and weight say: an additive layer,
/// as a breath or a flinch over whatever plays below.
void AddOnto(std::span<math::Transform> a, std::span<const math::Transform> b,
             std::span<const math::Transform> reference, std::span<const float> mask, float weight);

/// A mask that takes the nodes named, and every node below them, at 1, and the rest at 0: an upper body from the
/// spine, an arm from its shoulder.
[[nodiscard]] std::vector<float> MaskFrom(std::span<const std::int32_t> parents, std::span<const std::string> names,
                                          std::span<const std::string> roots);

/// Moves a node, and all that hangs from it, to a place in model space, as far as the weight says: a shoulder, to where
/// an arm that is to bend needs it.
void MoveNode(std::span<math::Transform> local, std::span<const std::int32_t> parents, std::uint32_t node,
              const glm::vec3& to, float weight);

/// Bends a chain of three nodes (a shoulder, an elbow, a hand; a hip, a knee, a foot) so that the last one reaches
/// a target in model space, the middle one bending towards a pole, by changing the first two's local rotations.
/// weight 0 changes nothing. A target out of reach stretches the chain straight towards it, and has the first node go
/// along by as much as rootGoes at most: a shoulder goes with an arm that reaches far.
void SolveTwoBone(std::span<math::Transform> local, std::span<const std::int32_t> parents, std::uint32_t root,
                  std::uint32_t middle, std::uint32_t end, const glm::vec3& target, const glm::vec3& pole, float weight,
                  float rootGoes = 0.0f);

/// A node of a look-at chain, and its share of the turn: a spine takes a little, the head the most.
struct LookJoint {
    std::uint32_t node = 0;
    float share = 1.0f;
};

/// Turns a chain, from the spine to the head, so that the last node's forward (an axis of its own space) points
/// towards a target in model space. Each joint turns by its share of what is left, up to maxAngle radians in all.
void LookAt(std::span<math::Transform> local, std::span<const std::int32_t> parents, std::span<const LookJoint> chain,
            const glm::vec3& forward, const glm::vec3& target, float maxAngle, float weight);

/// A named moment of a clip: a footstep, a reload's click (ADR-0142).
struct ClipEvent {
    std::string name;
    float time = 0.0f;
};

/// The events passed going from one time to the next in a clip of a duration: those after from and up to to; a loop
/// that wrapped passes those to the end, then those from the start.
void EventsPassed(std::span<const ClipEvent> events, float from, float to, bool wrapped,
                  std::vector<std::string>& passed);

} // namespace daidalos::animation
