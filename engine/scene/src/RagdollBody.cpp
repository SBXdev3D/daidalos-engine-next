// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "RagdollBody.hpp"

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Hair.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace daidalos::scene {
namespace {

constexpr const char* kModule = "scene";

} // namespace

math::Transform Decompose(const glm::mat4& matrix) {
    math::Transform transform;
    transform.translation = glm::vec3(matrix[3]);
    transform.scale = glm::vec3(glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])),
                                glm::length(glm::vec3(matrix[2])));
    const glm::mat3 axes(glm::vec3(matrix[0]) / transform.scale.x, glm::vec3(matrix[1]) / transform.scale.y,
                         glm::vec3(matrix[2]) / transform.scale.z);
    transform.rotation = glm::normalize(glm::quat_cast(axes));
    return transform;
}

glm::mat4 WorldOf(const ecs::World& world, ecs::Entity entity) {
    glm::mat4 matrix(1.0f);
    for (ecs::Entity current = entity; !current.IsNull(); current = world.Parent(current)) {
        const ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(current);
        if (local == nullptr) {
            break;
        }
        matrix = math::ToMatrix(*local) * matrix;
    }
    return matrix;
}

std::vector<std::size_t> OrderNodes(const ecs::World& world, const animation::Animator& animator,
                                    std::vector<ecs::Entity>& nodes, std::vector<int>& parents) {
    const std::vector<ecs::Entity>& targets = animator.Targets();
    std::unordered_map<ecs::Entity, std::size_t> indexOf;
    for (std::size_t index = 0; index < targets.size(); ++index) {
        indexOf.emplace(targets[index], index);
    }
    const auto parentOf = [&](std::size_t index) -> std::optional<std::size_t> {
        const auto found = indexOf.find(world.Parent(targets[index]));
        return found != indexOf.end() ? std::optional(found->second) : std::nullopt;
    };
    std::vector<std::size_t> order;
    std::vector<int> placed(targets.size(), -1);
    const auto place = [&](auto& self, std::size_t index) -> int {
        if (placed[index] >= 0) {
            return placed[index];
        }
        const std::optional<std::size_t> parent = parentOf(index);
        const int parentAt = parent.has_value() ? self(self, *parent) : -1;
        placed[index] = static_cast<int>(order.size());
        order.push_back(index);
        nodes.push_back(targets[index]);
        parents.push_back(parentAt);
        return placed[index];
    };
    for (std::size_t index = 0; index < targets.size(); ++index) {
        if (!world.IsAlive(targets[index])) {
            continue;
        }
        // Hair hangs from the body and is no part of it: saved bodies do not hold it (ADR-0231).
        const NodeName* named = world.TryGet<NodeName>(targets[index]);
        if (named == nullptr || !named->value.starts_with(kHairNode)) {
            place(place, index);
        }
    }
    return order;
}

physics::RagdollPartPose PoseOf(const glm::mat4& world) {
    const math::Transform transform = Decompose(world);
    return {.position = transform.translation, .rotation = transform.rotation};
}

core::Result<RagdollBody> MakeRagdollBody(const ecs::World& world, const animation::Animator& animator,
                                          ecs::Entity model, const RagdollFile& file) {
    const auto invalid = [](std::string message) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule, std::move(message));
    };
    const std::vector<math::Transform>& restPose = animator.Clips().restPose;
    RagdollBody body;
    body.order = OrderNodes(world, animator, body.nodes, body.parents);
    const std::vector<std::size_t>& order = body.order;

    // Where each node is now and at rest, in the world: the rest pose stands where the model stands.
    const glm::mat4 root = WorldOf(world, model);
    const float unit = glm::length(glm::vec3(root[0]));
    std::vector<glm::mat4> now(order.size());
    std::vector<glm::mat4> rest(order.size());
    for (std::size_t at = 0; at < order.size(); ++at) {
        const int parent = body.parents[at];
        const ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(body.nodes[at]);
        const glm::mat4 current = local != nullptr ? math::ToMatrix(*local) : glm::mat4(1.0f);
        const glm::mat4 still = order[at] < restPose.size() ? math::ToMatrix(restPose[order[at]]) : current;
        now[at] = (parent >= 0 ? now[static_cast<std::size_t>(parent)] : root) * current;
        rest[at] = (parent >= 0 ? rest[static_cast<std::size_t>(parent)] : root) * still;
    }

    // The parts, each with its node and the part of its nearest ancestor bone.
    std::unordered_map<std::string_view, std::size_t> nodeNamed;
    for (std::size_t at = 0; at < body.nodes.size(); ++at) {
        if (const NodeName* named = world.TryGet<NodeName>(body.nodes[at])) {
            nodeNamed.emplace(named->value, at);
        }
    }
    float shares = 0.0f;
    for (const RagdollFilePart& part : file.parts) {
        shares += part.mass;
    }
    body.desc.material = file.material;
    std::unordered_map<std::size_t, int> partAt;
    for (std::size_t index = 0; index < file.parts.size(); ++index) {
        const auto found = nodeNamed.find(file.parts[index].bone);
        if (found == nodeNamed.end()) {
            return core::MakeError(
                core::ErrorCode::NotFound, kModule,
                std::format("Ragdoll part {}: the model has no bone \"{}\"", index, file.parts[index].bone));
        }
        partAt.emplace(found->second, static_cast<int>(index));
    }
    for (std::size_t index = 0; index < file.parts.size(); ++index) {
        const RagdollFilePart& from = file.parts[index];
        const std::size_t node = nodeNamed.find(from.bone)->second;
        int parent = -1;
        for (int above = body.parents[node]; above >= 0 && parent < 0;
             above = body.parents[static_cast<std::size_t>(above)]) {
            if (const auto part = partAt.find(static_cast<std::size_t>(above)); part != partAt.end()) {
                parent = part->second;
            }
        }
        if ((index == 0) != (parent < 0) || parent >= static_cast<int>(index)) {
            return invalid(std::format("Ragdoll part {} (\"{}\"): {}", index, from.bone,
                                       index == 0   ? "the first part must be the root of the others"
                                       : parent < 0 ? "no part moves a bone above it"
                                                    : "it must come after the part of the bone above it"));
        }
        physics::RagdollPart part;
        part.parent = parent;
        part.shape = from.shape;
        part.shape.size *= unit;
        part.shape.center *= unit;
        part.mass = file.mass * from.mass / shares;
        part.joint = from.joint;
        part.jointPosition = from.jointPosition * unit;
        part.axis = from.axis;
        part.across = from.across;
        part.swing = from.swing;
        part.lowest = from.lowest;
        part.highest = from.highest;
        part.friction = from.friction;
        body.desc.parts.push_back(part);
        body.rest.push_back(PoseOf(rest[node]));
        body.pose.push_back(PoseOf(now[node]));
        body.partNodes.push_back(node);
        body.scales.push_back(Decompose(now[node]).scale);
    }
    return body;
}

} // namespace daidalos::scene
