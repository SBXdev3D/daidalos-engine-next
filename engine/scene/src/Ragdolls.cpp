// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Bodies.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Ragdolls.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>

#include <simdjson.h>

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "JsonTree.hpp"

namespace daidalos::scene {

namespace {

constexpr std::string_view kModule = "scene";

using Element = simdjson::dom::element;

/// Reads one object of the file, naming the file and where in it in errors.
class Reader {
public:
    Reader(std::string_view file, std::string where) : m_file(file), m_where(std::move(where)) {}

    [[nodiscard]] tl::unexpected<core::Error> Invalid(std::string_view key, std::string_view what) const {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               std::format("{}: {}\"{}\" {}", m_file, m_where, key, what));
    }

    [[nodiscard]] core::Result<float> Number(Element value, std::string_view key) const {
        double number = 0.0;
        if (value.get_double().get(number) != simdjson::SUCCESS || !detail::Fits(number)) {
            return Invalid(key, "must be a number");
        }
        return static_cast<float>(number);
    }

    [[nodiscard]] core::Result<std::vector<float>> Numbers(Element value, std::string_view key,
                                                           std::size_t count) const {
        simdjson::dom::array array;
        if (value.get_array().get(array) != simdjson::SUCCESS || array.size() != count) {
            return Invalid(key, std::format("must be a list of {} numbers", count));
        }
        std::vector<float> numbers;
        for (Element item : array) {
            DAI_TRY_ASSIGN(float number, Number(item, key));
            numbers.push_back(number);
        }
        return numbers;
    }

    [[nodiscard]] core::Result<glm::vec3> Vector(Element value, std::string_view key) const {
        DAI_TRY_ASSIGN(std::vector<float> numbers, Numbers(value, key, 3));
        return glm::vec3(numbers[0], numbers[1], numbers[2]);
    }

    /// Two angles in degrees, as radians.
    [[nodiscard]] core::Result<glm::vec2> Angles(Element value, std::string_view key) const {
        DAI_TRY_ASSIGN(std::vector<float> numbers, Numbers(value, key, 2));
        return glm::radians(glm::vec2(numbers[0], numbers[1]));
    }

    [[nodiscard]] core::Result<std::string_view> Text(Element value, std::string_view key) const {
        std::string_view text;
        if (value.get_string().get(text) != simdjson::SUCCESS) {
            return Invalid(key, "must be a string");
        }
        return text;
    }

private:
    std::string_view m_file;
    std::string m_where;
};

core::Result<RagdollFilePart> ReadPart(std::string_view file, std::size_t index, Element element) {
    const Reader reader(file, std::format("part {}: ", index));
    simdjson::dom::object object;
    if (element.get_object().get(object) != simdjson::SUCCESS) {
        return reader.Invalid("parts", "must hold objects");
    }
    RagdollFilePart part;
    bool hasBone = false;
    bool hasSize = false;
    for (const auto [key, value] : object) {
        if (key == "bone") {
            DAI_TRY_ASSIGN(const std::string_view bone, reader.Text(value, key));
            part.bone = bone;
            hasBone = !bone.empty();
        } else if (key == "shape") {
            DAI_TRY_ASSIGN(const std::string_view name, reader.Text(value, key));
            const std::optional<physics::ShapeKind> shape = BodyShapeOf(name);
            if (!shape.has_value() || *shape == physics::ShapeKind::Hull) {
                return reader.Invalid(key, "must be box, sphere, cylinder or capsule");
            }
            part.shape.kind = *shape;
        } else if (key == "size") {
            DAI_TRY_ASSIGN(part.shape.size, reader.Vector(value, key));
            if (glm::any(glm::lessThanEqual(part.shape.size, glm::vec3(0.0f)))) {
                return reader.Invalid(key, "must be more than 0 along each axis");
            }
            hasSize = true;
        } else if (key == "center") {
            DAI_TRY_ASSIGN(part.shape.center, reader.Vector(value, key));
        } else if (key == "mass") {
            DAI_TRY_ASSIGN(part.mass, reader.Number(value, key));
            if (part.mass <= 0.0f) {
                return reader.Invalid(key, "must be more than 0");
            }
        } else if (key == "joint") {
            DAI_TRY_ASSIGN(const std::string_view joint, reader.Text(value, key));
            if (joint == "swingTwist") {
                part.joint = physics::RagdollJointKind::SwingTwist;
            } else if (joint == "hinge") {
                part.joint = physics::RagdollJointKind::Hinge;
            } else {
                return reader.Invalid(key, "must be swingTwist or hinge");
            }
        } else if (key == "jointPosition") {
            DAI_TRY_ASSIGN(part.jointPosition, reader.Vector(value, key));
        } else if (key == "axis" || key == "across") {
            DAI_TRY_ASSIGN(const glm::vec3 axis, reader.Vector(value, key));
            if (glm::length(axis) < 1e-6f) {
                return reader.Invalid(key, "must not be zero");
            }
            (key == "axis" ? part.axis : part.across) = glm::normalize(axis);
        } else if (key == "swing") {
            DAI_TRY_ASSIGN(part.swing, reader.Angles(value, key));
            if (glm::any(glm::lessThan(part.swing, glm::vec2(0.0f))) ||
                glm::any(glm::greaterThan(part.swing, glm::vec2(glm::radians(180.0f))))) {
                return reader.Invalid(key, "must be two angles from 0 to 180 degrees");
            }
        } else if (key == "limits") {
            DAI_TRY_ASSIGN(const glm::vec2 limits, reader.Angles(value, key));
            if (limits.x > 0.0f || limits.y < 0.0f || limits.x < -glm::radians(180.0f) ||
                limits.y > glm::radians(180.0f)) {
                return reader.Invalid(key, "must go from -180 to 0 degrees, then from 0 to 180 degrees");
            }
            part.lowest = limits.x;
            part.highest = limits.y;
        } else if (key == "friction") {
            DAI_TRY_ASSIGN(part.friction, reader.Number(value, key));
            if (part.friction < 0.0f) {
                return reader.Invalid(key, "must be 0 or more");
            }
        } else {
            return reader.Invalid(key, "is not a known key");
        }
    }
    if (!hasBone) {
        return reader.Invalid("bone", "is missing");
    }
    if (!hasSize) {
        return reader.Invalid("size", "is missing");
    }
    return part;
}

/// A matrix's translation, rotation and scale, for matrices without shear.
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

/// The world matrix of an entity, from the local transforms of it and its ancestors: world transforms may be a
/// frame old.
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

/// Lists the nodes of the Animator's model in ragdoll, parents before children, and returns the index of each in
/// the Animator's targets. The same model gives the same order.
std::vector<std::size_t> OrderNodes(const ecs::World& world, const animation::Animator& animator, Ragdoll& ragdoll) {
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
        ragdoll.nodes.push_back(targets[index]);
        ragdoll.parents.push_back(parentAt);
        return placed[index];
    };
    for (std::size_t index = 0; index < targets.size(); ++index) {
        if (world.IsAlive(targets[index])) {
            place(place, index);
        }
    }
    return order;
}

physics::RagdollPartPose PoseOf(const glm::mat4& world) {
    const math::Transform transform = Decompose(world);
    return {.position = transform.translation, .rotation = transform.rotation};
}

/// Points the ragdoll's motors at its clip where it is now, or lets it go limp once the drive is over.
void Drive(physics::PhysicsWorld& physics, Ragdoll& ragdoll) {
    if (ragdoll.driveLeft <= 0.0f || ragdoll.clips == nullptr) {
        std::vector<physics::RagdollPartPose> limp(ragdoll.partNodes.size());
        physics.DriveRagdoll(ragdoll.handle, limp, 0.0f);
        ragdoll.clips.reset();
        return;
    }
    // The clip's pose, over the pose it fell in for what the clip does not move.
    std::vector<math::Transform> pose(ragdoll.clips->restPose.size());
    for (std::size_t at = 0; at < ragdoll.nodes.size(); ++at) {
        pose[ragdoll.targetOf[at]] = ragdoll.fellPose[at];
    }
    animation::SamplePose(ragdoll.clips->clips[ragdoll.driveClip], ragdoll.age, pose);
    std::vector<glm::mat4> matrices(ragdoll.nodes.size());
    for (std::size_t at = 0; at < ragdoll.nodes.size(); ++at) {
        const int parent = ragdoll.parents[at];
        matrices[at] = (parent >= 0 ? matrices[static_cast<std::size_t>(parent)] : glm::mat4(1.0f)) *
                       math::ToMatrix(pose[ragdoll.targetOf[at]]);
    }
    std::vector<physics::RagdollPartPose> target;
    for (const std::size_t node : ragdoll.partNodes) {
        target.push_back(PoseOf(matrices[node]));
    }
    physics.DriveRagdoll(ragdoll.handle, target, ragdoll.driveStrength);
}

} // namespace

core::Result<RagdollFile> ParseRagdoll(std::string_view json, std::string_view name) {
    simdjson::dom::parser parser;
    const simdjson::padded_string padded(json);
    Element root;
    if (const simdjson::error_code error = parser.parse(padded).get(root); error != simdjson::SUCCESS) {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               std::format("{}: not JSON ({})", name, simdjson::error_message(error)));
    }
    const Reader reader(name, "");
    simdjson::dom::object object;
    if (root.get_object().get(object) != simdjson::SUCCESS) {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               std::format("{}: the file must be an object", name));
    }
    RagdollFile file;
    for (const auto [key, value] : object) {
        if (key == "parts") {
            simdjson::dom::array parts;
            if (value.get_array().get(parts) != simdjson::SUCCESS || parts.size() == 0) {
                return reader.Invalid(key, "must be a list of parts");
            }
            for (Element part : parts) {
                DAI_TRY_ASSIGN(RagdollFilePart read, ReadPart(name, file.parts.size(), part));
                file.parts.push_back(std::move(read));
            }
        } else if (key == "mass") {
            DAI_TRY_ASSIGN(file.mass, reader.Number(value, key));
            if (file.mass <= 0.0f) {
                return reader.Invalid(key, "must be more than 0");
            }
        } else if (key == "friction") {
            DAI_TRY_ASSIGN(file.material.friction, reader.Number(value, key));
        } else if (key == "restitution") {
            DAI_TRY_ASSIGN(file.material.restitution, reader.Number(value, key));
        } else if (key == "linearDamping") {
            DAI_TRY_ASSIGN(file.material.linearDamping, reader.Number(value, key));
        } else if (key == "angularDamping") {
            DAI_TRY_ASSIGN(file.material.angularDamping, reader.Number(value, key));
        } else if (key == "drive") {
            simdjson::dom::object drive;
            if (value.get_object().get(drive) != simdjson::SUCCESS) {
                return reader.Invalid(key, "must be an object with \"clip\", \"seconds\" and \"strength\"");
            }
            RagdollDrive read;
            for (const auto [field, setting] : drive) {
                if (field == "clip") {
                    DAI_TRY_ASSIGN(const std::string_view clip, reader.Text(setting, field));
                    read.clip = clip;
                } else if (field == "seconds") {
                    DAI_TRY_ASSIGN(read.seconds, reader.Number(setting, field));
                } else if (field == "strength") {
                    DAI_TRY_ASSIGN(read.strength, reader.Number(setting, field));
                } else {
                    return reader.Invalid(field, "is not a known key of \"drive\"");
                }
            }
            file.drive = std::move(read);
        } else if (key == "surface") {
            DAI_TRY_ASSIGN(const std::string_view surface, reader.Text(value, key));
            file.surface = surface;
        } else {
            return reader.Invalid(key, "is not a known key");
        }
    }
    if (file.parts.empty()) {
        return reader.Invalid("parts", "is missing");
    }
    for (std::size_t index = 0; index < file.parts.size(); ++index) {
        for (std::size_t other = 0; other < index; ++other) {
            if (file.parts[other].bone == file.parts[index].bone) {
                return core::MakeError(core::ErrorCode::ParseError, kModule,
                                       std::format("{}: parts {} and {} move the same bone \"{}\"", name, other, index,
                                                   file.parts[index].bone));
            }
        }
    }
    return file;
}

core::Result<void> StartRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model,
                                const RagdollFile& file, const glm::vec3& velocity, const RagdollDrive* drive) {
    const auto invalid = [](std::string message) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule, std::move(message));
    };
    const animation::Animator* animator = world.TryGet<animation::Animator>(model);
    if (animator == nullptr) {
        return invalid("A ragdoll needs a model with an Animator");
    }
    const std::vector<math::Transform>& restPose = animator->Clips().restPose;
    Ragdoll ragdoll;
    ragdoll.surface = file.surface;
    const std::vector<std::size_t> order = OrderNodes(world, *animator, ragdoll);

    // Where each node is now and at rest, in the world: the rest pose stands where the model stands.
    const glm::mat4 root = WorldOf(world, model);
    const float unit = glm::length(glm::vec3(root[0]));
    std::vector<glm::mat4> now(order.size());
    std::vector<glm::mat4> rest(order.size());
    for (std::size_t at = 0; at < order.size(); ++at) {
        const int parent = ragdoll.parents[at];
        const ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(ragdoll.nodes[at]);
        const glm::mat4 current = local != nullptr ? math::ToMatrix(*local) : glm::mat4(1.0f);
        const glm::mat4 still = order[at] < restPose.size() ? math::ToMatrix(restPose[order[at]]) : current;
        now[at] = (parent >= 0 ? now[static_cast<std::size_t>(parent)] : root) * current;
        rest[at] = (parent >= 0 ? rest[static_cast<std::size_t>(parent)] : root) * still;
    }

    // The parts, each with its node and the part of its nearest ancestor bone.
    std::unordered_map<std::string_view, std::size_t> nodeNamed;
    for (std::size_t at = 0; at < ragdoll.nodes.size(); ++at) {
        if (const NodeName* named = world.TryGet<NodeName>(ragdoll.nodes[at])) {
            nodeNamed.emplace(named->value, at);
        }
    }
    float shares = 0.0f;
    for (const RagdollFilePart& part : file.parts) {
        shares += part.mass;
    }
    physics::RagdollDesc desc;
    desc.material = file.material;
    std::vector<physics::RagdollPartPose> restPoses;
    std::vector<physics::RagdollPartPose> poses;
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
        for (int above = ragdoll.parents[node]; above >= 0 && parent < 0;
             above = ragdoll.parents[static_cast<std::size_t>(above)]) {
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
        desc.parts.push_back(part);
        restPoses.push_back(PoseOf(rest[node]));
        poses.push_back(PoseOf(now[node]));
        ragdoll.partNodes.push_back(node);
        ragdoll.scales.push_back(Decompose(now[node]).scale);
    }
    DAI_TRY_ASSIGN(ragdoll.handle, physics.AddRagdoll(desc, restPoses, poses));
    physics.SetRagdollVelocity(ragdoll.handle, velocity);
    if (drive == nullptr && file.drive.has_value()) {
        drive = &*file.drive;
    }
    if (drive != nullptr && drive->seconds > 0.0f && drive->strength > 0.0f) {
        if (const std::optional<std::size_t> clip = animator->Clips().Find(drive->clip)) {
            ragdoll.clips = animator->ClipsShared();
            ragdoll.driveClip = *clip;
            ragdoll.driveLeft = drive->seconds;
            ragdoll.driveStrength = drive->strength;
            ragdoll.targetOf = order;
            for (const ecs::Entity node : ragdoll.nodes) {
                const ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(node);
                ragdoll.fellPose.push_back(local != nullptr ? static_cast<const math::Transform&>(*local)
                                                            : math::Transform{});
            }
            Drive(physics, ragdoll);
        }
    }
    world.Remove<animation::Animator>(model);
    world.Add<Ragdoll>(model, std::move(ragdoll));
    return {};
}

void UpdateRagdolls(ecs::World& world, physics::PhysicsWorld& physics, float step) {
    std::vector<physics::RagdollPartPose> pose;
    std::vector<glm::mat4> matrices;
    std::vector<int> partOf;
    world.Each<Ragdoll>([&](ecs::Entity model, Ragdoll& ragdoll) {
        if (ragdoll.IsFrozen()) {
            return;
        }
        pose.resize(ragdoll.partNodes.size());
        physics.RagdollPose(ragdoll.handle, pose);
        partOf.assign(ragdoll.nodes.size(), -1);
        for (std::size_t part = 0; part < ragdoll.partNodes.size(); ++part) {
            partOf[ragdoll.partNodes[part]] = static_cast<int>(part);
        }
        // Driven bones go where their parts are; the bones between keep their pose under their parents.
        const glm::mat4 root = WorldOf(world, model);
        matrices.resize(ragdoll.nodes.size());
        for (std::size_t at = 0; at < ragdoll.nodes.size(); ++at) {
            const int parent = ragdoll.parents[at];
            const glm::mat4& above = parent >= 0 ? matrices[static_cast<std::size_t>(parent)] : root;
            ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(ragdoll.nodes[at]);
            if (local == nullptr) {
                matrices[at] = above;
                continue;
            }
            if (partOf[at] < 0) {
                matrices[at] = above * math::ToMatrix(*local);
                continue;
            }
            const auto part = static_cast<std::size_t>(partOf[at]);
            const math::Transform placed{
                .translation = pose[part].position, .rotation = pose[part].rotation, .scale = ragdoll.scales[part]};
            matrices[at] = math::ToMatrix(placed);
            static_cast<math::Transform&>(*local) = Decompose(glm::inverse(above) * matrices[at]);
        }
        ragdoll.age += step;
        if (ragdoll.driveLeft > 0.0f) {
            ragdoll.driveLeft -= step;
            Drive(physics, ragdoll);
        }
        if (physics.IsRagdollSleeping(ragdoll.handle) || ragdoll.age >= kRagdollLongestFall) {
            physics.RemoveRagdoll(ragdoll.handle);
            ragdoll.handle = {};
        }
    });
}

std::vector<math::Transform> RagdollBones(const ecs::World& world, ecs::Entity model) {
    std::vector<math::Transform> bones;
    if (const Ragdoll* ragdoll = world.TryGet<Ragdoll>(model)) {
        for (const ecs::Entity node : ragdoll->nodes) {
            const ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(node);
            bones.push_back(local != nullptr ? static_cast<const math::Transform&>(*local) : math::Transform{});
        }
    }
    return bones;
}

core::Result<void> LayRagdoll(ecs::World& world, ecs::Entity model, std::span<const math::Transform> bones) {
    const animation::Animator* animator = world.TryGet<animation::Animator>(model);
    if (animator == nullptr) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule, "A ragdoll needs a model with an Animator");
    }
    Ragdoll ragdoll;
    OrderNodes(world, *animator, ragdoll);
    if (ragdoll.nodes.size() != bones.size()) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule,
                               std::format("A pose of {} bones for a model of {}", bones.size(), ragdoll.nodes.size()));
    }
    for (std::size_t at = 0; at < bones.size(); ++at) {
        if (ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(ragdoll.nodes[at])) {
            local->translation = bones[at].translation;
            local->rotation = bones[at].rotation;
        }
    }
    world.Remove<animation::Animator>(model);
    world.Add<Ragdoll>(model, std::move(ragdoll));
    return {};
}

void FreezeRagdoll(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity model) {
    if (Ragdoll* ragdoll = world.TryGet<Ragdoll>(model); ragdoll != nullptr && !ragdoll->IsFrozen()) {
        physics.RemoveRagdoll(ragdoll->handle);
        ragdoll->handle = {};
    }
}

} // namespace daidalos::scene
