// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "ThirdPerson.hpp"

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>

#include "Combat.hpp"
#include "Factory.hpp"

namespace manor {

using namespace daidalos;

namespace {

constexpr float kArmLength = 2.4f;     // Meters behind the shoulder.
constexpr float kShoulder = 0.45f;     // Meters right of the head.
constexpr float kStandingHead = 1.55f; // The arm's pivot above the feet.
constexpr float kCrouchingHead = 1.0f;
constexpr float kWallMargin = 0.25f; // Meters the camera keeps from a wall.
constexpr float kArmRegrow = 3.0f;   // Meters a second the arm lengthens again once a wall is passed.
constexpr float kTurnRate = glm::radians(540.0f);
constexpr float kTurning = 0.3f;    // Meters a second: slower than this, the body keeps its facing.
constexpr float kFootReach = 0.45f; // Meters a foot may be set up or down a step.
constexpr float kFootProbe = 0.6f;  // Meters above the foot its ray starts.

/// The player's body seen from behind, a component of the player's entity.
struct Body {
    ecs::Entity model;
    ecs::Entity camera;
    float yaw = 0.0f;
    float speed = 0.0f;
    /// Meters from the head to the camera, which walls shorten at once and which grows back slowly.
    float arm = kArmLength;
    /// Meters the body is lowered so that its lower foot reaches a lower step.
    float lowered = 0.0f;
    glm::vec3 lastFeet{0.0f};
    bool started = false;
    bool crouched = false;
    bool dead = false;
    std::shared_ptr<const animation::BlendSpace> walking;
    std::shared_ptr<const animation::BlendSpace> crouching;
    std::array<std::optional<std::size_t>, 2> legs;
    std::array<std::uint32_t, 2> feet{};
    std::array<std::uint32_t, 2> knees{};
};

/// Meters a second a clip's root travels across the ground, in the model's space (ADR-0143: the root carries it).
float ClipSpeed(const animation::ClipSet& clips, std::size_t clip, std::uint32_t root) {
    const animation::Clip& played = clips.clips[clip];
    for (const resources::AnimationChannel& channel : played.channels) {
        if (channel.node == root && channel.path == resources::AnimationPath::Translation && played.duration > 0.0f) {
            glm::vec3 moved = glm::vec3(channel.values.back() - channel.values.front());
            // Through the root's parents' scale, as the model shows it.
            for (std::int32_t parent = clips.parents[root]; parent != animation::kNoParent;
                 parent = clips.parents[static_cast<std::size_t>(parent)]) {
                moved *= clips.restPose[static_cast<std::size_t>(parent)].scale;
            }
            return glm::length(glm::vec2(moved.x, moved.z)) / played.duration;
        }
    }
    return 0.0f;
}

std::optional<std::uint32_t> NodeNamed(const animation::ClipSet& clips, std::string_view name) {
    const auto found = std::ranges::find(clips.names, name);
    return found == clips.names.end() ? std::nullopt
                                      : std::optional(static_cast<std::uint32_t>(found - clips.names.begin()));
}

glm::vec3 Forward(float yaw) {
    return {-std::sin(yaw), 0.0f, -std::cos(yaw)};
}

void Update(scene::Scene& scene, ecs::Entity playerEntity, float delta) {
    ecs::World& world = scene.World();
    auto& player = world.Get<sandbox::Player>(playerEntity);
    Body& body = world.Get<Body>(playerEntity);
    if (!world.IsAlive(body.model) || delta <= 0.0f) {
        return;
    }
    physics::PhysicsWorld& physics = scene.Physics();
    const physics::BodyId self = physics.CharacterBody(player.character);
    const glm::vec3 eye = world.Get<ecs::LocalTransform>(playerEntity).translation;
    const glm::vec3 feet = eye - (math::kUp * player.eyeHeight);
    if (!body.started) {
        body.lastFeet = feet;
        body.yaw = player.yaw;
        body.started = true;
    }

    // Facing where it goes, turning fast but not at once; speed from what the capsule moved.
    const glm::vec3 moved = (feet - body.lastFeet) / delta;
    const float speed = glm::length(glm::vec2(moved.x, moved.z));
    body.speed = glm::mix(body.speed, speed, 1.0f - std::exp(-10.0f * delta));
    if (speed > kTurning && !player.dead) {
        body.yaw = TurnTowards(body.yaw, std::atan2(-moved.x, -moved.z), kTurnRate * delta);
    }
    body.lastFeet = feet;

    auto* animator = world.TryGet<animation::Animator>(body.model);
    if (animator != nullptr) {
        if (player.dead && !body.dead) {
            body.dead = true;
            animator->Play("death", {.loop = false, .fade = 0.2f});
        } else if (!player.dead && player.crouching != body.crouched) {
            body.crouched = player.crouching;
            animator->PlayBlend(body.crouched ? body.crouching : body.walking, {.fade = 0.25f});
        }
        animator->SetParameter({body.speed, 0.0f});
        static_cast<void>(animator->TakeRootMotion()); // The capsule moves the body; the clips play in place.
    }

    // Feet on steps (ADR-0142): each foot's ground under where the clip puts it, and the body lowered to reach the
    // lower one. The pose is last frame's, as the model's place.
    float lowest = 0.0f;
    const ecs::WorldTransform* placed = world.TryGet<ecs::WorldTransform>(body.model);
    if (animator != nullptr && placed != nullptr && !animator->ModelPose().empty()) {
        // Where the clip puts the feet, before last frame's IK moved them: aiming from the IK's own result would
        // climb a step higher every frame.
        const std::span<const glm::mat4> pose = animator->AnimatedModelPose();
        const glm::vec3 facing = Forward(body.yaw);
        for (std::size_t side = 0; side < 2; ++side) {
            if (!body.legs[side].has_value()) {
                continue;
            }
            const glm::vec3 foot = glm::vec3(placed->matrix * pose[body.feet[side]][3]);
            const glm::vec3 knee = glm::vec3(placed->matrix * pose[body.knees[side]][3]);
            // Where the foot would be if the body were not lowered, and the ground under it.
            const glm::vec3 unlowered = foot + (math::kUp * body.lowered);
            const glm::vec3 from{unlowered.x, feet.y + kFootProbe, unlowered.z};
            const std::optional<physics::RayHit> ground =
                physics.CastRay(from, -math::kUp, kFootProbe + kFootReach, self);
            const float step = ground.has_value() ? ground->position.y - feet.y : 0.0f;
            if (ground.has_value() && std::abs(step) < kFootReach && !player.dead) {
                lowest = std::min(lowest, step);
                animator->SetIkTarget(*body.legs[side], unlowered + (math::kUp * step), knee + facing, 1.0f);
            } else {
                animator->SetIkTarget(*body.legs[side], foot, knee + facing, 0.0f);
            }
        }
    }
    body.lowered = glm::mix(body.lowered, -lowest, 1.0f - std::exp(-12.0f * delta));

    auto& model = world.Get<ecs::LocalTransform>(body.model);
    model.translation = feet - (math::kUp * body.lowered);
    model.rotation = glm::angleAxis(body.yaw, math::kUp);
    // The first-person weapons are not seen from behind (25.1 puts guns in her hands).
    sandbox::HideWeapons(scene, playerEntity);

    if (scene.InCinematic()) {
        return;
    }
    // The spring arm, shortened by what stands between the head and where the camera would be.
    const glm::vec3 head = feet + (math::kUp * (player.crouching ? kCrouchingHead : kStandingHead));
    const ArmPose wanted = PlaceArm(head, player.yaw, player.pitch, kArmLength, kShoulder, kArmLength * 2.0f, 0.0f);
    const glm::vec3 toward = wanted.camera - head;
    const float reach = glm::length(toward);
    const std::optional<physics::RayHit> wall = physics.CastRay(head, toward / reach, reach + kWallMargin, self);
    const float free = wall.has_value() ? std::max(wall->distance - kWallMargin, 0.1f) : reach;
    body.arm = std::min(free, body.arm + (kArmRegrow * delta));
    auto& camera = world.Get<ecs::LocalTransform>(body.camera);
    camera.translation = head + ((toward / reach) * body.arm);
    camera.rotation = math::FromYawPitchRoll(player.yaw, player.pitch, 0.0f);
    // The player's eyes were the camera; photo mode's and cinematics' cameras are left alone.
    if (scene.ActiveCamera() == playerEntity) {
        scene.SetActiveCamera(body.camera);
    }
}

} // namespace

ArmPose PlaceArm(const glm::vec3& head, float yaw, float pitch, float length, float offset, float wallDistance,
                 float margin) {
    const glm::quat view = math::FromYawPitchRoll(yaw, pitch, 0.0f);
    const glm::vec3 back = view * -math::kForward;
    const glm::vec3 right = view * math::kRight;
    const glm::vec3 camera = head + (right * offset) + (back * length);
    const glm::vec3 toward = camera - head;
    const float reach = glm::length(toward);
    if (wallDistance < reach && reach > 0.0f) {
        return {head, head + ((toward / reach) * std::max(wallDistance - margin, 0.0f))};
    }
    return {head, camera};
}

float TurnTowards(float yaw, float target, float step) {
    float difference = std::remainder(target - yaw, glm::two_pi<float>());
    difference = std::clamp(difference, -step, step);
    return std::remainder(yaw + difference, glm::two_pi<float>());
}

core::Result<void> AddThirdPerson(scene::Scene& scene, std::string_view model) {
    ecs::World& world = scene.World();
    ecs::Entity playerEntity;
    world.Each<sandbox::Player>([&playerEntity](ecs::Entity entity, const sandbox::Player&) { playerEntity = entity; });
    if (playerEntity.IsNull()) {
        return core::MakeError(core::ErrorCode::InvalidState, "manor", "No player to give a body to");
    }
    DAI_TRY_ASSIGN(const scene::Model* loaded, scene.Assets().LoadModel(model));
    DAI_TRY_ASSIGN(const ecs::Entity root, scene::Instantiate(world, *loaded));

    Body body;
    body.model = root;
    body.yaw = world.Get<sandbox::Player>(playerEntity).yaw;
    body.camera = world.Create();
    world.Add<ecs::LocalTransform>(body.camera);
    world.Add<ecs::WorldTransform>(body.camera);
    const scene::Camera* eyes = world.TryGet<scene::Camera>(playerEntity);
    world.Add<scene::Camera>(body.camera, eyes != nullptr ? *eyes : scene::Camera{});

    if (auto* animator = world.TryGet<animation::Animator>(root)) {
        const animation::ClipSet& clips = animator->Clips();
        const std::optional<std::uint32_t> rootNode = NodeNamed(clips, "Root");
        const auto clip = [&clips](std::string_view name) { return clips.Find(name); };
        const auto idle = clip("idle");
        const auto walk = clip("walk");
        const auto jog = clip("jog");
        const auto run = clip("run");
        const auto crouchIdle = clip("crouch_idle");
        const auto crouchWalk = clip("crouch_walk");
        if (!rootNode || !idle || !walk || !jog || !run || !crouchIdle || !crouchWalk) {
            return core::MakeError(core::ErrorCode::NotFound, "manor",
                                   std::format("'{}' lacks the Root node or a locomotion clip", model));
        }
        // Each clip where its feet keep pace with the ground: at the speed its root travels.
        const float walkSpeed = ClipSpeed(clips, *walk, *rootNode);
        const float jogSpeed = ClipSpeed(clips, *jog, *rootNode);
        const float runSpeed = ClipSpeed(clips, *run, *rootNode);
        const float crouchSpeed = ClipSpeed(clips, *crouchWalk, *rootNode);
        DAI_LOG_INFO("manor", "Locomotion speeds: walk {:.2f}, jog {:.2f}, run {:.2f}, crouched {:.2f} m/s", walkSpeed,
                     jogSpeed, runSpeed, crouchSpeed);
        body.walking = std::make_shared<const animation::BlendSpace>(animation::MakeBlendSpace(
            {{*idle, {0.0f, 0.0f}}, {*walk, {walkSpeed, 0.0f}}, {*jog, {jogSpeed, 0.0f}}, {*run, {runSpeed, 0.0f}}}));
        body.crouching = std::make_shared<const animation::BlendSpace>(
            animation::MakeBlendSpace({{*crouchIdle, {0.0f, 0.0f}}, {*crouchWalk, {crouchSpeed, 0.0f}}}));
        animator->SetRootMotion("Root");
        animator->PlayBlend(body.walking);
        // The legs, for feet on steps.
        const std::array<std::array<std::string_view, 3>, 2> legs{
            {{"thigh_l", "calf_l", "foot_l"}, {"thigh_r", "calf_r", "foot_r"}}};
        for (std::size_t side = 0; side < 2; ++side) {
            body.legs[side] = animator->AddTwoBoneIk(legs[side][0], legs[side][1], legs[side][2]);
            body.knees[side] = NodeNamed(clips, legs[side][1]).value_or(0);
            body.feet[side] = NodeNamed(clips, legs[side][2]).value_or(0);
        }
    }
    world.Add<Body>(playerEntity, std::move(body));

    scene.FrameSystems().Add("Third person", [&scene, playerEntity](ecs::World& world, core::Seconds delta) {
        if (world.IsAlive(playerEntity) && world.Has<Body>(playerEntity)) {
            Update(scene, playerEntity, static_cast<float>(delta.count()));
        }
    });
    return {};
}

} // namespace manor
