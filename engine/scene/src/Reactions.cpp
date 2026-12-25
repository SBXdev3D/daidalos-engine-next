// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Reactions.hpp>

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <format>
#include <limits>
#include <utility>

#include "RagdollBody.hpp"

namespace daidalos::scene {
namespace {

constexpr std::string_view kModule = "scene";

// A blow on what carries the body: how much of it throws the rest the other way.
constexpr float kTrips = 0.6f;

/// Where a model's space is in its simulation: turned as the model is, where it stood when it began.
glm::mat4 PlaceOf(const ecs::World& world, ecs::Entity model, const Reaction& reaction) {
    glm::mat4 place = WorldOf(world, model);
    place[3] = glm::vec4(reaction.place, 1.0f);
    return place;
}

std::vector<physics::RagdollPartPose> HeldPose(const animation::Animator& animator, const Reaction& reaction,
                                               const glm::mat4& place) {
    std::vector<physics::RagdollPartPose> pose;
    pose.reserve(reaction.nodes.size());
    for (const std::uint32_t node : reaction.nodes) {
        pose.push_back(PoseOf(place * animator.HeldModelPose()[node]));
    }
    return pose;
}

std::vector<glm::quat> Turned(const physics::PhysicsWorld& physics, const Reaction& reaction) {
    std::vector<physics::RagdollPartPose> pose(reaction.nodes.size());
    physics.RagdollPose(reaction.handle, pose);
    std::vector<glm::quat> turned(pose.size(), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    for (std::size_t part = 0; part < pose.size(); ++part) {
        if (const int above = reaction.parents[part]; above >= 0) {
            turned[part] =
                glm::normalize(glm::inverse(pose[static_cast<std::size_t>(above)].rotation) * pose[part].rotation);
        }
    }
    return turned;
}

/// What the physics holds: the parts that never give, and those that give once a blow is over, unless they hang.
void Hold(physics::PhysicsWorld& physics, Reaction& reaction) {
    std::vector<std::uint8_t> held(reaction.nodes.size());
    for (std::size_t part = 0; part < held.size(); ++part) {
        held[part] = reaction.hangs[part] == 0 && (reaction.gives[part] == 0 || reaction.left <= 0.0f) ? 1 : 0;
    }
    if (held != reaction.held) {
        reaction.held = std::move(held);
        physics.HoldRagdoll(reaction.handle, reaction.held);
    }
}

/// For each part, whether it gives: it is, or hangs from, one of the bones named, or the heaviest of what the first
/// part holds.
std::vector<std::uint8_t> Giving(const ecs::World& world, const RagdollBody& body,
                                 const std::vector<std::string>& bones) {
    const std::vector<physics::RagdollPart>& parts = body.desc.parts;
    std::vector<std::uint8_t> gives(parts.size(), 0);
    if (bones.empty()) {
        std::vector<float> holds(parts.size(), 0.0f);
        std::size_t heaviest = 0;
        for (std::size_t part = parts.size(); part-- > 1;) {
            holds[part] += parts[part].mass;
            if (parts[part].parent > 0) {
                holds[static_cast<std::size_t>(parts[part].parent)] += holds[part];
            } else if (heaviest == 0 || holds[part] > holds[heaviest]) {
                heaviest = part;
            }
        }
        for (std::size_t part = 1; part < parts.size(); ++part) {
            gives[part] = part == heaviest || gives[static_cast<std::size_t>(parts[part].parent)] != 0 ? 1 : 0;
        }
        return gives;
    }
    for (std::size_t part = 1; part < parts.size(); ++part) {
        for (int node = static_cast<int>(body.partNodes[part]); node >= 0 && gives[part] == 0;
             node = body.parents[static_cast<std::size_t>(node)]) {
            const auto* named = world.TryGet<NodeName>(body.nodes[static_cast<std::size_t>(node)]);
            gives[part] = named != nullptr && std::ranges::find(bones, named->value) != bones.end() ? 1 : 0;
        }
    }
    return gives;
}

/// The body's reaction, begun if it has none.
core::Result<Reaction*> Begin(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                              const RagdollFile& file, const ReactionOptions& options) {
    if (Reaction* found = world.TryGet<Reaction>(model)) {
        return found;
    }
    const animation::Animator* animator = world.TryGet<animation::Animator>(model);
    if (animator == nullptr || animator->ModelPose().empty()) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule,
                               "Only a model whose Animator has posed it reacts");
    }
    DAI_TRY_ASSIGN(RagdollBody body, MakeRagdollBody(world, *animator, model, file));
    body.desc.apart = true;
    Reaction reaction;
    reaction.options = options;
    reaction.place = glm::vec3(WorldOf(world, model)[3]);
    const std::size_t count = body.partNodes.size();
    for (std::size_t part = 0; part < count; ++part) {
        reaction.nodes.push_back(static_cast<std::uint32_t>(body.order[body.partNodes[part]]));
        reaction.parents.push_back(body.desc.parts[part].parent);
    }
    reaction.gives = Giving(world, body, options.gives);
    reaction.hangs.assign(count, 0);
    reaction.hurt.assign(count, 0.0f);
    DAI_TRY_ASSIGN(reaction.handle, physics.AddRagdoll(body.desc, body.rest, body.pose));
    reaction.now = Turned(physics, reaction);
    reaction.before = reaction.now;
    return &world.Add<Reaction>(model, std::move(reaction));
}

} // namespace

core::Result<void> Strike(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model, const RagdollFile& file,
                          const glm::vec3& point, const glm::vec3& impulse, const ReactionOptions& options) {
    DAI_TRY_ASSIGN(Reaction * reaction, Begin(world, physics, model, file, options));
    reaction->options = options;
    const glm::vec3 there = point + reaction->place - glm::vec3(WorldOf(world, model)[3]);
    const std::span<const physics::BodyId> parts = physics.RagdollParts(reaction->handle);
    std::vector<physics::RagdollPartPose> pose(parts.size());
    physics.RagdollPose(reaction->handle, pose);
    std::size_t nearest = 0;
    std::size_t heaviest = 0;
    const float unit = Decompose(WorldOf(world, model)).scale.x;
    float closest = std::numeric_limits<float>::max();
    for (std::size_t part = 0; part < parts.size(); ++part) {
        const glm::vec3 middle = pose[part].position + (pose[part].rotation * file.parts[part].shape.center * unit);
        if (const float away = glm::distance(middle, there); away < closest) {
            closest = away;
            nearest = part;
        }
        if (reaction->gives[part] != 0 && (heaviest == 0 || file.parts[part].mass > file.parts[heaviest].mass)) {
            heaviest = part;
        }
    }
    reaction->left = options.seconds;
    Hold(physics, *reaction);
    glm::vec3 push = impulse;
    if (const float size = glm::length(push); size > options.most) {
        push *= options.most / size;
    }
    if (reaction->gives[nearest] != 0 || reaction->hangs[nearest] != 0) {
        reaction->hurt[nearest] = options.heals;
        physics.AddImpulseAt(parts[nearest], push, there);
    } else if (heaviest > 0) {
        const glm::vec3 middle =
            pose[heaviest].position + (pose[heaviest].rotation * file.parts[heaviest].shape.center * unit);
        physics.AddImpulseAt(parts[heaviest], glm::vec3(-push.x, 0.0f, -push.z) * kTrips, middle);
    }
    return {};
}

core::Result<void> LetHang(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                           const RagdollFile& file, std::string_view bone, const ReactionOptions& options) {
    const auto found = std::ranges::find(file.parts, bone, &RagdollFilePart::bone);
    if (found == file.parts.end()) {
        return core::MakeError(core::ErrorCode::NotFound, kModule, std::format("No part moves the bone \"{}\"", bone));
    }
    DAI_TRY_ASSIGN(Reaction * reaction, Begin(world, physics, model, file, options));
    const auto first = static_cast<std::size_t>(found - file.parts.begin());
    // Parents come first, so those below are found on the way.
    reaction->hangs[first] = 1;
    for (std::size_t part = first + 1; part < reaction->hangs.size(); ++part) {
        if (const int above = reaction->parents[part]; above >= 0 && reaction->hangs[static_cast<std::size_t>(above)]) {
            reaction->hangs[part] = 1;
        }
    }
    Hold(physics, *reaction);
    return {};
}

void StopReacting(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model) {
    const Reaction* reaction = world.TryGet<Reaction>(model);
    if (reaction == nullptr) {
        return;
    }
    physics.RemoveRagdoll(reaction->handle);
    world.Remove<Reaction>(model);
    if (auto* animator = world.TryGet<animation::Animator>(model)) {
        animator->SetTurned({});
    }
}

void DriveReactions(ecs::World& world, physics::PhysicsWorld& physics, float step) {
    world.Each<Reaction, animation::Animator>(
        [&](ecs::Entity model, Reaction& reaction, const animation::Animator& animator) {
            const std::vector<physics::RagdollPartPose> pose =
                HeldPose(animator, reaction, PlaceOf(world, model, reaction));
            const std::span<const physics::BodyId> parts = physics.RagdollParts(reaction.handle);
            std::vector<float> strengths(parts.size(), 0.0f);
            for (std::size_t part = 0; part < parts.size(); ++part) {
                if (reaction.held[part] != 0) {
                    physics.MoveKinematic(parts[part], pose[part].position, pose[part].rotation, step);
                } else if (reaction.hangs[part] == 0) {
                    const float weak = reaction.options.heals > 0.0f
                                           ? reaction.options.hurt * reaction.hurt[part] / reaction.options.heals
                                           : 0.0f;
                    strengths[part] = reaction.options.strength * (1.0f - weak);
                }
            }
            physics.DriveRagdoll(reaction.handle, pose, strengths, reaction.options.frequency);
        });
}

void ReadReactions(ecs::World& world, physics::PhysicsWorld& physics, float step) {
    std::vector<ecs::Entity> over;
    world.Each<Reaction>([&](ecs::Entity model, Reaction& reaction) {
        reaction.before = std::move(reaction.now);
        reaction.now = Turned(physics, reaction);
        for (float& hurt : reaction.hurt) {
            hurt = std::max(hurt - step, 0.0f);
        }
        if (reaction.left > 0.0f) {
            reaction.left -= step;
            Hold(physics, reaction);
        }
        if (reaction.left <= 0.0f && std::ranges::none_of(reaction.hangs, [](std::uint8_t hangs) { return hangs; })) {
            over.push_back(model);
        }
    });
    // Not inside Each: letting one go takes its component away.
    for (const ecs::Entity model : over) {
        StopReacting(world, physics, model);
    }
}

void ShowReactions(ecs::World& world, float alpha) {
    world.Each<Reaction, animation::Animator>(
        [alpha](ecs::Entity, const Reaction& reaction, animation::Animator& animator) {
            const float shown =
                reaction.options.fades > 0.0f ? std::clamp(reaction.left / reaction.options.fades, 0.0f, 1.0f) : 1.0f;
            const float blow = shown * shown * (3.0f - (2.0f * shown));
            std::vector<animation::TurnedNode> turned;
            for (std::size_t part = 0; part < reaction.nodes.size(); ++part) {
                const int above = reaction.parents[part];
                if (above < 0 || reaction.held[part] != 0) {
                    continue;
                }
                glm::quat to = reaction.now[part];
                if (glm::dot(reaction.before[part], to) < 0.0f) {
                    to = -to;
                }
                turned.push_back({.node = reaction.nodes[part],
                                  .against = reaction.nodes[static_cast<std::size_t>(above)],
                                  .rotation = glm::normalize(glm::slerp(reaction.before[part], to, alpha)),
                                  .weight = reaction.hangs[part] != 0 ? 1.0f : blow});
            }
            animator.SetTurned(std::move(turned));
        });
}

} // namespace daidalos::scene
