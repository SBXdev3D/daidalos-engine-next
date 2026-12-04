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
// Metres behind the surface the camera's centre sees that a weak point's middle may lie: a body's capsule is wider
// than the body.
constexpr float kWeakPointDepth = 0.7f;
constexpr float kWallMargin = 0.25f; // Meters the camera keeps from a wall.
constexpr float kArmRegrow = 3.0f;   // Meters a second the arm lengthens again once a wall is passed.
constexpr float kTurnRate = glm::radians(540.0f);
constexpr float kTurning = 0.3f;    // Meters a second: slower than this, the body keeps its facing.
constexpr float kFootReach = 0.45f; // Meters a foot may be set up or down a step.
constexpr float kFootProbe = 0.6f;  // Meters above the foot its ray starts.
// Aiming (ADR-0145): the arm comes in over the shoulder, she faces the view, and the reticle tightens held still.
constexpr float kAimArm = 1.15f;
constexpr float kAimShoulder = 0.55f;
constexpr float kAimTurnRate = glm::radians(900.0f);
constexpr float kQuickTurnRate = glm::radians(1080.0f);
constexpr float kAimSlowdown = 0.4f;
constexpr float kFocusTime = 1.2f; // Seconds held still to tighten fully.
constexpr float kAimPitchRange = glm::radians(60.0f);
constexpr float kAimReach = 200.0f;   // Meters the camera's centre looks for what it aims at.
constexpr float kTightSpread = 0.12f; // Of the weapon's spread, steady.
constexpr float kWideSpread = 2.5f;   // Moving or just raised.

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
    // Aiming (ADR-0145).
    const input::InputState* input = nullptr;
    const input::ActionMap* actions = nullptr;
    bool holdAim = false;
    ecs::Entity pistol;
    bool aiming = false;
    float shoulder = 1.0f;
    float armWanted = kArmLength;
    float shoulderOffset = kShoulder;
    /// From 0, just raised or moving, to 1, held still: the reticle tightens and the shots with it.
    float focus = 0.0f;
    float quickTurn = 0.0f;
    float lastViewYaw = 0.0f;
    float lastSinceShot = 0.0f;
    bool reloading = false;
    std::size_t upper = 0;
    std::size_t recoil = 0;
    std::shared_ptr<const animation::BlendSpace> aimSpace;
    std::uint32_t hand = 0;
    std::uint32_t forearm = 0;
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

    // The manor's actions: aiming lets the gun fire and slows her; the shoulder swaps; the quick turn.
    const input::InputState& input = *body.input;
    const input::ActionMap& actions = *body.actions;
    const bool free = !player.dead && !scene.InCinematic() && !player.held.IsValid();
    body.aiming = free && (body.holdAim || actions.IsDown(input, Aim) || actions.Value(input, AimTrigger) > 0.5f);
    // The weapon put away (ADR-0188): aiming draws it first.
    if (player.holstered) {
        if (body.aiming) {
            sandbox::DrawWeapon(player);
        }
        body.aiming = false;
    }
    if (actions.WasPressed(input, SwapShoulder)) {
        body.shoulder = -body.shoulder;
    }
    if (free && actions.WasPressed(input, QuickTurn) && body.quickTurn <= 0.0f) {
        player.yaw += glm::pi<float>();
        body.quickTurn = 0.4f;
    }
    body.quickTurn = std::max(body.quickTurn - delta, 0.0f);
    player.mayFire = body.aiming;
    player.speedScale = body.aiming ? kAimSlowdown : 1.0f;
    player.showCrosshair = false;

    // Facing where it goes, turning fast but not at once, or the view while aiming and turning round; speed from what
    // the capsule moved.
    const glm::vec3 moved = (feet - body.lastFeet) / delta;
    const float speed = glm::length(glm::vec2(moved.x, moved.z));
    body.speed = glm::mix(body.speed, speed, 1.0f - std::exp(-10.0f * delta));
    if (body.quickTurn > 0.0f) {
        body.yaw = TurnTowards(body.yaw, player.yaw, kQuickTurnRate * delta);
    } else if (body.aiming) {
        body.yaw = TurnTowards(body.yaw, player.yaw, kAimTurnRate * delta);
    } else if (speed > kTurning && !player.dead) {
        body.yaw = TurnTowards(body.yaw, std::atan2(-moved.x, -moved.z), kTurnRate * delta);
    }
    body.lastFeet = feet;

    // The reticle tightens while the aim is held still, opens as she moves or the view turns, and a shot opens it.
    const float viewTurn = std::abs(std::remainder(player.yaw - body.lastViewYaw, glm::two_pi<float>())) / delta;
    body.lastViewYaw = player.yaw;
    if (!body.aiming) {
        body.focus = 0.0f;
    } else if (body.speed > 0.2f || viewTurn > 1.0f) {
        body.focus = std::max(body.focus - (2.0f * delta), 0.0f);
    } else {
        body.focus = std::min(body.focus + (delta / kFocusTime), 1.0f);
    }
    const bool shot = player.sinceShot < body.lastSinceShot;
    body.lastSinceShot = player.sinceShot;
    if (shot) {
        body.focus *= 0.3f;
    }
    player.spreadScale = glm::mix(kWideSpread, kTightSpread, body.focus);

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
        // The upper body: the aim, up and down with the view, or the reload; nothing over the walk otherwise.
        if (player.reloading) {
            if (!body.reloading) {
                animator->Play("pistol_reload", {.loop = false, .fade = 0.15f, .restart = true}, body.upper);
            }
            animator->SetLayerWeight(body.upper, 1.0f, 0.15f);
        } else if (body.aiming) {
            // Again after a reload; the same space already playing goes on.
            animator->PlayBlend(body.aimSpace, {.fade = 0.15f}, body.upper);
            animator->SetLayerWeight(body.upper, 1.0f, 0.15f);
        } else {
            animator->SetLayerWeight(body.upper, 0.0f, 0.25f);
        }
        body.reloading = player.reloading;
        animator->SetParameter({std::clamp(player.pitch / kAimPitchRange, -1.0f, 1.0f), 0.0f}, body.upper);
        if (shot) {
            animator->Play("pistol_shoot", {.loop = false, .fade = 0.0f, .restart = true}, body.recoil);
        }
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
    // The first-person weapons are not seen from behind: she holds her own.
    sandbox::HideWeapons(scene, playerEntity);

    if (scene.InCinematic()) {
        return;
    }
    // The spring arm, shortened by what stands between the head and where the camera would be.
    const glm::vec3 head = feet + (math::kUp * (player.crouching ? kCrouchingHead : kStandingHead));
    const float blend = 1.0f - std::exp(-10.0f * delta);
    body.armWanted = glm::mix(body.armWanted, body.aiming ? kAimArm : kArmLength, blend);
    body.shoulderOffset =
        glm::mix(body.shoulderOffset, body.shoulder * (body.aiming ? kAimShoulder : kShoulder), blend);
    const ArmPose wanted =
        PlaceArm(head, player.yaw, player.pitch, body.armWanted, body.shoulderOffset, body.armWanted * 4.0f, 0.0f);
    const glm::vec3 toward = wanted.camera - head;
    const float reach = glm::length(toward);
    const std::optional<physics::RayHit> wall = physics.CastRay(head, toward / reach, reach + kWallMargin, self);
    const float open = wall.has_value() ? std::max(wall->distance - kWallMargin, 0.1f) : reach;
    body.arm = std::min(open, body.arm + (kArmRegrow * delta));
    auto& camera = world.Get<ecs::LocalTransform>(body.camera);
    camera.translation = head + ((toward / reach) * body.arm);
    camera.rotation = math::FromYawPitchRoll(player.yaw, player.pitch, 0.0f);

    // Shots go where the camera's centre sees, from her eyes (ADR-0145).
    const glm::vec3 view = camera.rotation * math::kForward;
    const std::optional<physics::RayHit> seen = physics.CastRay(camera.translation, view, kAimReach, self);
    player.aimPoint = seen.has_value() ? seen->position : camera.translation + (view * kAimReach);
    // A weak point (ADR-0165) the centre passes near enough, before what it sees or just inside it: there.
    if (const std::optional<glm::vec3> weak = sandbox::WeakPointSeen(
            scene, camera.translation, view, (seen.has_value() ? seen->distance : kAimReach) + kWeakPointDepth)) {
        player.aimPoint = *weak;
    }

    // The pistol in her right hand: along the forearm, or at what she aims at.
    if (world.IsAlive(body.pistol) && animator != nullptr && placed != nullptr && !animator->ModelPose().empty()) {
        const std::span<const glm::mat4> pose = animator->ModelPose();
        const glm::vec3 hand = glm::vec3(placed->matrix * pose[body.hand][3]);
        const glm::vec3 elbow = glm::vec3(placed->matrix * pose[body.forearm][3]);
        glm::vec3 barrel = hand - elbow;
        if (body.aiming) {
            barrel = *player.aimPoint - hand;
        }
        if (glm::length(barrel) > 1e-4f) {
            barrel = glm::normalize(barrel);
            auto& gun = world.Get<ecs::LocalTransform>(body.pistol);
            gun.rotation = glm::quatLookAtRH(barrel, std::abs(barrel.y) > 0.95f ? math::kForward : math::kUp);
            gun.translation = hand + (barrel * 0.06f);
            // Not in her hand while it is put away (ADR-0188).
            gun.scale = glm::vec3(player.holstered ? 0.0f : 1.0f);
        }
    }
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

float ReticleOpening(float focus) {
    return 1.0f - std::clamp(focus, 0.0f, 1.0f);
}

void DrawReticle(ui::Canvas& canvas, scene::Scene& scene) {
    const Body* body = nullptr;
    scene.World().Each<Body>([&body](ecs::Entity /*entity*/, const Body& found) { body = &found; });
    if (body == nullptr || !body->aiming || scene.InCinematic()) {
        return;
    }
    const glm::vec2 center = canvas.Size() * 0.5f;
    const float gap = 8.0f + (36.0f * ReticleOpening(body->focus));
    const glm::vec4 color{1.0f, 1.0f, 1.0f, 0.85f};
    canvas.FillRect({center - glm::vec2(1.5f), glm::vec2(3.0f)}, color);
    for (const glm::vec2 direction :
         {glm::vec2(1.0f, 0.0f), glm::vec2(-1.0f, 0.0f), glm::vec2(0.0f, 1.0f), glm::vec2(0.0f, -1.0f)}) {
        // Each tick 12 units long, its near end gap units from the centre.
        const glm::vec2 size = direction.x != 0.0f ? glm::vec2(12.0f, 2.0f) : glm::vec2(2.0f, 12.0f);
        canvas.FillRect({center + (direction * (gap + 6.0f)) - (size * 0.5f), size}, color);
    }
}

core::Result<void> AddThirdPerson(scene::Scene& scene, const ThirdPersonSetup& setup) {
    const std::string_view model = setup.model;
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
    body.input = setup.input;
    body.actions = setup.actions;
    body.holdAim = setup.holdAim;
    if (setup.input == nullptr || setup.actions == nullptr) {
        return core::MakeError(core::ErrorCode::InvalidArgument, "manor", "The third person needs input and actions");
    }
    // Her pistol: a model of its own, placed at her hand each frame.
    if (core::Result<const scene::Model*> pistol = scene.Assets().LoadModel(setup.pistol)) {
        if (core::Result<ecs::Entity> held = scene::Instantiate(world, **pistol)) {
            body.pistol = *held;
        }
    } else {
        DAI_LOG_WARNING("manor", "No pistol to hold: {}", core::Format(pistol.error()));
    }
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
        // The upper body's layer, from the middle of the spine, for the aim and the reload; and the recoil added on.
        const auto aimDown = clip("pistol_aim_down");
        const auto aimLevel = clip("pistol_aim");
        const auto aimUp = clip("pistol_aim_up");
        if (!aimDown || !aimLevel || !aimUp || !clip("pistol_shoot") || !clip("pistol_reload")) {
            return core::MakeError(core::ErrorCode::NotFound, "manor", std::format("'{}' lacks a pistol clip", model));
        }
        body.aimSpace = std::make_shared<const animation::BlendSpace>(
            animation::MakeBlendSpace({{*aimDown, {-1.0f, 0.0f}}, {*aimLevel, {0.0f, 0.0f}}, {*aimUp, {1.0f, 0.0f}}}));
        body.upper = animator->AddLayer({.roots = {"spine_02"}});
        animator->SetLayerWeight(body.upper, 0.0f, 0.0f);
        body.recoil = animator->AddLayer({.roots = {"spine_02"}, .additive = true});
        body.hand = NodeNamed(clips, "hand_r").value_or(0);
        body.forearm = NodeNamed(clips, "lowerarm_r").value_or(0);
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
