// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "FirstPersonBody.hpp"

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
#include <cmath>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Factory.hpp"
#include "FirstPerson.hpp"
#include "game/world/Ladders.hpp"

namespace manor {

using namespace daidalos;

namespace {

/// She is as tall as where her eyes are: her model is made larger.
constexpr float kScale = 0.94f;
constexpr glm::vec3 kEyes{0.0f, 1.615f, -0.13f}; // Where the model has them as it rests, in metres.
constexpr std::string_view kFlashlight = "Items/flashlight.gltf";
constexpr glm::vec3 kWorn{-0.085f, 1.235f, -0.175f}; // Its foot, as the model rests.
constexpr float kMostTurn = glm::radians(55.0f);     // Of her hips, from where she looks.
constexpr float kBehind = glm::radians(100.0f);      // From ahead: she goes backwards to what is further round.
constexpr float kTurnRate = 7.0f;
constexpr float kStill = 0.15f; // Metres a second: slower, she stands.
constexpr float kShiftRate = 7.0f;
constexpr float kLooksOver = 0.30f; // Metres that her head comes forward as she looks down.
constexpr float kFarthest = 0.6f;   // Metres her eyes may be ahead of her feet.
constexpr float kArmRate = 9.0f;
constexpr float kHolds = 0.9f; // An arm this much where it goes has what it holds.
constexpr float kShoulderGoes = 0.12f;
// The left foot comes down at this share of the walk's cycle.
constexpr float kLeftLands = 0.65f;
// How much of a turn of her head up or down each joint takes.
constexpr std::array<std::pair<std::string_view, float>, 4> kNods{
    {{"spine_02", 0.08f}, {"spine_03", 0.08f}, {"neck_01", 0.34f}, {"head", 0.40f}}};
constexpr std::array<std::string_view, 3> kSpine{"spine_01", "spine_02", "spine_03"};
constexpr float kMostNod = glm::radians(65.0f);
constexpr std::array<std::string_view, 15> kFingers{"thumb_01", "thumb_02",  "thumb_03",  "index_01",  "index_02",
                                                    "index_03", "middle_01", "middle_02", "middle_03", "ring_01",
                                                    "ring_02",  "ring_03",   "pinky_01",  "pinky_02",  "pinky_03"};

struct Arm {
    std::size_t ik = 0;
    std::uint32_t hand = 0;
    std::array<std::uint32_t, kFingers.size()> fingers{};
    float weight = 0.0f;
    /// What drove it last, which it leaves from.
    glm::vec3 wrist{0.0f};
    glm::vec3 elbow{0.0f};
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<glm::quat, kFingers.size()> bent{};
};

/// Her body, a component of the player's entity.
struct Body {
    ecs::Entity model;
    /// Her head, her hair, her eyes: what she never sees of herself.
    std::vector<ecs::Entity> head;
    std::vector<ecs::Entity> clothes;
    ecs::Entity arms;
    /// The models that she sees, their arms, and the flashlight on her chest.
    ecs::Entity shirt;
    ecs::Entity waist;
    /// The plain shapes that cast the shadows of her body, of her shirt and of her arms (ADR-0244): her detailed
    /// model casts none.
    ecs::Entity shadow;
    ecs::Entity shirtShadow;
    ecs::Entity armsShadow;
    std::vector<ecs::Entity> seenArms;
    std::vector<ecs::Entity> held;
    ecs::Entity flashlight;
    std::shared_ptr<const animation::BlendSpace> walking;
    std::shared_ptr<const animation::BlendSpace> crouching;
    std::array<glm::vec2, 4> strides{};
    std::array<glm::vec2, 4> crouchedStrides{};
    std::array<Arm, 2> limbs;
    std::uint32_t root = 0;
    std::uint32_t headNode = 0;
    std::array<std::uint32_t, kSpine.size()> spine{};
    std::array<std::uint32_t, kNods.size()> nods{};
    glm::vec3 eyesInHead{0.0f};
    glm::vec3 lastFeet{0.0f};
    glm::vec3 lastCarried{0.0f};
    glm::vec2 velocity{0.0f};
    /// How far ahead of her feet her eyes are, across the ground, as she faces.
    glm::vec2 shift{0.0f};
    float turn = 0.0f;
    bool started = false;
    bool walks = false;
    bool backwards = false;
    bool crouched = false;
    bool dead = false;
};

std::optional<std::uint32_t> NodeNamed(const animation::ClipSet& clips, std::string_view name) {
    const auto found = std::ranges::find(clips.names, name);
    return found == clips.names.end() ? std::nullopt
                                      : std::optional(static_cast<std::uint32_t>(found - clips.names.begin()));
}

glm::quat RotationOf(const glm::mat4& matrix) {
    return glm::normalize(
        glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                                 glm::normalize(glm::vec3(matrix[2])))));
}

/// A clip's speed across the ground and the metres of its cycle, of two steps.
glm::vec2 StrideOf(const animation::ClipSet& clips, std::size_t index, std::uint32_t root) {
    const animation::Clip& clip = clips.clips[index];
    for (const resources::AnimationChannel& channel : clip.channels) {
        if (channel.node == root && channel.path == resources::AnimationPath::Translation && clip.duration > 0.0f) {
            glm::vec3 moved = glm::vec3(channel.values.back() - channel.values.front());
            for (std::int32_t parent = clips.parents[root]; parent != animation::kNoParent;
                 parent = clips.parents[static_cast<std::size_t>(parent)]) {
                moved *= clips.restPose[static_cast<std::size_t>(parent)].scale;
            }
            const float metres = glm::length(glm::vec2(moved.x, moved.z)) * kScale;
            return {metres / clip.duration, metres};
        }
    }
    return glm::vec2(0.0f);
}

void Show(ecs::World& world, ecs::Entity entity, const scene::RayVisibility& visibility) {
    if (auto* seen = world.TryGet<scene::RayVisibility>(entity)) {
        *seen = visibility;
    }
}

/// Where an arm that she sees has its wrist, its elbow, its hand and its fingers.
void Copy(const ecs::World& world, ecs::Entity player, const ArmSource& source, bool right, Arm& arm) {
    const auto* animator = world.TryGet<animation::Animator>(source.model);
    const auto* local = world.TryGet<ecs::LocalTransform>(source.model);
    const auto* eyes = world.TryGet<ecs::LocalTransform>(player);
    if (animator == nullptr || local == nullptr || eyes == nullptr || animator->ModelPose().empty()) {
        return;
    }
    const animation::ClipSet& clips = animator->Clips();
    const std::string_view side = right ? "_r" : "_l";
    const auto node = [&](std::string_view name) { return NodeNamed(clips, std::format("{}{}", name, side)); };
    const auto hand = node("hand");
    const auto elbow = node("lowerarm");
    if (!hand || !elbow) {
        return;
    }
    const glm::mat4 place = math::ToMatrix(*eyes) * math::ToMatrix(*local);
    const std::span<const glm::mat4> pose = animator->ModelPose();
    arm.wrist = glm::vec3(place * pose[*hand][3]);
    arm.elbow = glm::vec3(place * pose[*elbow][3]);
    arm.turn = RotationOf(place * pose[*hand]);
    for (std::size_t index = 0; index < kFingers.size(); ++index) {
        if (const auto finger = node(kFingers[index])) {
            if (const auto* bent = world.TryGet<ecs::LocalTransform>(animator->Targets()[*finger])) {
                arm.bent[index] = bent->rotation;
            }
        }
    }
}

/// Her arms go where the ones are that she sees, and hang and swing without any.
bool MoveArms(ecs::World& world, ecs::Entity player, Body& body, animation::Animator& animator,
              const std::array<ArmSource, 2>& sources, const glm::quat& facing, float delta) {
    std::vector<animation::TurnedNode> turned;
    std::vector<animation::PosedNode> posed;
    bool shown = false;
    const glm::quat against =
        animator.ModelPose().empty() ? facing : facing * RotationOf(animator.ModelPose()[body.root]);
    for (std::size_t side = 0; side < body.limbs.size(); ++side) {
        Arm& arm = body.limbs[side];
        const bool driven = sources[side].shown && !body.dead;
        shown = shown || driven;
        if (driven) {
            Copy(world, player, sources[side], side == 1, arm);
        }
        arm.weight = glm::mix(driven ? 1.0f : 0.0f, arm.weight, std::exp(-kArmRate * delta));
        const float weight = arm.weight < 0.01f ? 0.0f : arm.weight > 0.99f ? 1.0f : arm.weight;
        animator.SetIkTarget(arm.ik, arm.wrist, arm.elbow, weight, kShoulderGoes);
        if (weight <= 0.0f) {
            continue;
        }
        turned.push_back({.node = arm.hand,
                          .against = body.root,
                          .rotation = glm::inverse(against) * arm.turn,
                          .weight = weight,
                          .shares = 0.75f});
        for (std::size_t index = 0; index < kFingers.size(); ++index) {
            posed.push_back({.node = arm.fingers[index], .rotation = arm.bent[index], .weight = weight});
        }
    }
    animator.SetTurned(std::move(turned));
    animator.SetPosed(std::move(posed));
    return shown;
}

/// Her walk, in step with the sound of her steps; or she stands, and turns by stepping.
void Walk(Body& body, animation::Animator& animator, const sandbox::Player& player, double gait) {
    const float speed = glm::length(body.velocity);
    const bool walks = speed > (body.walks ? kStill : kStill * 2.0f);
    if (walks != body.walks || player.crouching != body.crouched || !body.started) {
        body.walks = walks;
        body.crouched = player.crouching;
        if (walks) {
            animator.PlayBlend(body.crouched ? body.crouching : body.walking, {.speed = 0.0f, .fade = 0.25f});
        } else {
            animator.Play(body.crouched ? "crouch_idle" : "idle", {.fade = 0.3f});
        }
    }
    if (!walks) {
        return;
    }
    const float cycle = 2.0f * StrideAt(speed, player.crouching) * std::min(speed / 0.5f, 1.0f);
    animator.SetParameter({SpeedOfStride(cycle, body.crouched ? body.crouchedStrides : body.strides), 0.0f});
    const auto phase = static_cast<float>(gait * 0.5 - std::floor(gait * 0.5));
    animator.SetPhase(body.backwards ? kLeftLands - phase : kLeftLands + phase);
}

/// Her back turns to where she looks over hips that go elsewhere, and her head up and down with the view.
void Look(const Body& body, animation::Animator& animator, float pitch) {
    std::vector<animation::AddedTurn> added;
    for (const std::uint32_t joint : body.spine) {
        added.push_back(
            {.node = joint, .turn = glm::angleAxis(-body.turn / static_cast<float>(body.spine.size()), math::kUp)});
    }
    const float nod = std::clamp(pitch, -kMostNod, kMostNod);
    const glm::vec3 right = glm::angleAxis(-body.turn, math::kUp) * math::kRight;
    for (std::size_t index = 0; index < kNods.size(); ++index) {
        added.push_back({.node = body.nods[index], .turn = glm::angleAxis(nod * kNods[index].second, right)});
    }
    animator.SetAdded(std::move(added));
}

/// What sees what of her: her own eyes her clothes alone, a camera elsewhere all of her, and a cutscene none.
void ShowBody(scene::Scene& scene, ecs::Entity player, const Body& body, bool handsShown, ecs::Entity inHands) {
    ecs::World& world = scene.World();
    const bool hidden = scene.InCinematic();
    const bool own = scene.ActiveCamera() == player;
    const bool climbs = world.Get<sandbox::Player>(player).climbing;
    const auto seen = [&](bool camera, bool shadows) {
        return scene::RayVisibility{.camera = camera && !hidden,
                                    .shadows = shadows && !hidden,
                                    .reflections = !hidden,
                                    .indirect = !hidden,
                                    .wearer = true};
    };
    for (const ecs::Entity part : body.head) {
        Show(world, part, seen(!own, true));
    }
    for (const ecs::Entity part : body.clothes) {
        // Close to a ladder her eyes are over her chest: of her shirt she sees the lower half alone.
        const bool left = own && climbs && part == body.shirt;
        Show(world, part, seen(!own || (!body.dead && !left), !left));
    }
    Show(world, body.waist,
         {.camera = own && climbs && !body.dead && !hidden,
          .shadows = own && climbs && !hidden,
          .reflections = false,
          .indirect = false,
          .wearer = true});
    // The arms that she sees cast the shadows of hers, which are in the same place.
    Show(world, body.arms, seen(!own, !handsShown || !own));
    Show(world, body.shadow, seen(false, true));
    Show(world, body.shirtShadow, seen(false, !own || !climbs));
    Show(world, body.armsShadow, seen(false, !handsShown || !own));
    for (const ecs::Entity part : body.seenArms) {
        Show(world, part,
             {.camera = own, .shadows = own && handsShown, .reflections = false, .indirect = false, .wearer = true});
    }
    // A weapon that is not in her hands waits under her view; no mirror has it before her hand is on it.
    for (const ecs::Entity model : body.held) {
        const bool inHand = model == inHands;
        const bool held = inHand && body.limbs.back().weight > kHolds;
        Show(world, model,
             {.camera = own ? inHand : held, .shadows = held, .reflections = held, .indirect = held, .wearer = true});
    }
    Show(world, body.flashlight, seen(!own || !body.dead, true));
}

/// The flashlight on her chest (ADR-0239), on the strap's side, or none without its model.
ecs::Entity WearFlashlight(scene::Scene& scene, ecs::Entity chest, const glm::mat4& chestRests) {
    const core::Result<const scene::Model*> model = scene.Assets().LoadModel(kFlashlight);
    if (!model) {
        DAI_LOG_WARNING("manor", "No flashlight to wear: {}", core::Format(model.error()));
        return {};
    }
    ecs::World& world = scene.World();
    const core::Result<ecs::Entity> worn = scene::Instantiate(world, **model);
    if (!worn || !world.SetParent(*worn, chest)) {
        return {};
    }
    const glm::quat forward = glm::angleAxis(glm::pi<float>(), math::kUp);
    const glm::mat4 place = glm::inverse(chestRests) * math::ToMatrix({.translation = kWorn, .rotation = forward});
    auto& local = world.Get<ecs::LocalTransform>(*worn);
    local.translation = glm::vec3(place[3]);
    local.rotation = RotationOf(place);
    world.Add<scene::RayVisibility>(*worn);
    return *worn;
}

} // namespace

LegsGo LegsFor(glm::vec2 velocity) {
    if (glm::length(velocity) < 1e-3f) {
        return {};
    }
    // To the left, from straight ahead.
    float way = std::atan2(-velocity.x, velocity.y);
    LegsGo legs;
    if (std::abs(way) > kBehind) {
        legs.backwards = true;
        way = std::remainder(way + glm::pi<float>(), glm::two_pi<float>());
    }
    legs.turn = std::clamp(way, -kMostTurn, kMostTurn);
    return legs;
}

float SpeedOfStride(float cycle, std::array<glm::vec2, 4> clips) {
    for (std::size_t index = 1; index < clips.size(); ++index) {
        if (cycle <= clips[index].y && clips[index].y > clips[index - 1].y) {
            const float share =
                std::clamp((cycle - clips[index - 1].y) / (clips[index].y - clips[index - 1].y), 0.0f, 1.0f);
            return glm::mix(clips[index - 1].x, clips[index].x, share);
        }
    }
    return clips.back().x;
}

core::Result<void> AddFirstPersonBody(scene::Scene& scene, ecs::Entity player, const std::string& model,
                                      std::span<const ecs::Entity> held) {
    ecs::World& world = scene.World();
    DAI_TRY_ASSIGN(const scene::Model* loaded, scene.Assets().LoadModel(model));
    DAI_TRY_ASSIGN(const ecs::Entity root, scene::Instantiate(world, *loaded));
    const auto lacks = [&](std::string_view what) {
        world.Destroy(root);
        return core::MakeError(core::ErrorCode::NotFound, "manor", std::format("'{}' lacks {}", model, what));
    };
    auto* animator = world.TryGet<animation::Animator>(root);
    if (animator == nullptr) {
        return lacks("clips");
    }
    const animation::ClipSet& clips = animator->Clips();
    Body body;
    body.model = root;
    bool whole = true;
    const auto node = [&](std::string_view name) {
        const auto found = NodeNamed(clips, name);
        whole = whole && found.has_value();
        return found.value_or(0);
    };
    body.root = node("Root");
    body.headNode = node("head");
    for (std::size_t index = 0; index < kSpine.size(); ++index) {
        body.spine[index] = node(kSpine[index]);
    }
    for (std::size_t index = 0; index < kNods.size(); ++index) {
        body.nods[index] = node(kNods[index].first);
    }
    for (std::size_t side = 0; side < body.limbs.size(); ++side) {
        Arm& arm = body.limbs[side];
        const std::string_view end = side == 1 ? "_r" : "_l";
        arm.hand = node(std::format("hand{}", end));
        arm.ik = animator
                     ->AddTwoBoneIk(std::format("upperarm{}", end), std::format("lowerarm{}", end),
                                    std::format("hand{}", end))
                     .value_or(0);
        for (std::size_t index = 0; index < kFingers.size(); ++index) {
            arm.fingers[index] = node(std::format("{}{}", kFingers[index], end));
        }
    }
    const std::uint32_t chest = node("spine_03");
    if (!whole || !animator->SetRootMotion("Root") || !animator->SetClimber() ||
        !animator->SetFootwork(
            {.legs = {{{"thigh_l", "calf_l", "foot_l", "ball_l"}, {"thigh_r", "calf_r", "foot_r", "ball_r"}}},
             .pelvis = "pelvis",
             .walk = "walk",
             .stands = {"idle", "crouch_idle"}})) {
        return lacks("a bone");
    }
    std::array<std::size_t, 6> named{};
    constexpr std::array<std::string_view, 6> kClips{"idle", "walk", "jog", "run", "crouch_idle", "crouch_walk"};
    for (std::size_t index = 0; index < kClips.size(); ++index) {
        const auto found = clips.Find(kClips[index]);
        if (!found) {
            return lacks(std::format("the clip '{}'", kClips[index]));
        }
        named[index] = *found;
    }
    std::vector<animation::BlendPoint> points;
    for (std::size_t index = 0; index < 4; ++index) {
        body.strides[index] = index == 0 ? glm::vec2(0.0f) : StrideOf(clips, named[index], body.root);
        points.push_back({named[index], {body.strides[index].x, 0.0f}});
    }
    body.walking = std::make_shared<const animation::BlendSpace>(animation::MakeBlendSpace(std::move(points)));
    const glm::vec2 crouched = StrideOf(clips, named[5], body.root);
    body.crouchedStrides = {glm::vec2(0.0f), crouched, crouched, crouched};
    body.crouching = std::make_shared<const animation::BlendSpace>(
        animation::MakeBlendSpace({{named[4], {0.0f, 0.0f}}, {named[5], {crouched.x, 0.0f}}}));
    std::vector<glm::mat4> rest(clips.restPose.size());
    animation::ModelSpace(clips.restPose, clips.parents, rest);
    body.eyesInHead = glm::vec3(glm::inverse(rest[body.headNode]) * glm::vec4(kEyes, 1.0f));
    const ecs::Entity chestNode = animator->Targets()[chest];
    const glm::mat4 chestRest = rest[chest];

    // What is added to an entity may move the animator.
    const std::vector<std::string> names = clips.names;
    const std::vector<ecs::Entity> nodes = animator->Targets();
    for (std::size_t index = 0; index < names.size(); ++index) {
        const std::string& name = names[index];
        if (!name.starts_with("Investigator.")) {
            continue;
        }
        world.Add<scene::RayVisibility>(nodes[index]);
        if (name.ends_with(".shadow")) {
            body.shadow = nodes[index];
        } else if (name.ends_with(".shadow_shirt")) {
            body.shirtShadow = nodes[index];
        } else if (name.ends_with(".shadow_arms")) {
            body.armsShadow = nodes[index];
        } else if (name.ends_with(".arms")) {
            body.arms = nodes[index];
        } else if (name.ends_with(".waist")) {
            body.waist = nodes[index];
        } else if (name.ends_with(".shirt") || name.ends_with(".trousers") ||
                   name.find(".shoes") != std::string::npos) {
            body.clothes.push_back(nodes[index]);
            if (name.ends_with(".shirt")) {
                body.shirt = nodes[index];
            }
        } else {
            body.head.push_back(nodes[index]);
        }
    }
    body.flashlight = WearFlashlight(scene, chestNode, chestRest);

    // The weapons and the hands that she sees are where hers are: they cast shadows as part of her.
    for (const ecs::Entity holds : held) {
        std::vector<ecs::Entity> skinned;
        world.Each<scene::MeshRenderer>([&](ecs::Entity entity, scene::MeshRenderer& renderer) {
            renderer.castsShadows = renderer.castsShadows || world.IsDescendantOf(entity, holds);
        });
        world.Each<scene::SkinnedMeshRenderer>([&](ecs::Entity entity, scene::SkinnedMeshRenderer& renderer) {
            if (world.IsDescendantOf(entity, holds)) {
                renderer.castsShadows = true;
                skinned.push_back(entity);
            }
        });
        for (const ecs::Entity part : skinned) {
            world.Add<scene::RayVisibility>(part);
            body.seenArms.push_back(part);
        }
        if (world.IsAlive(holds)) {
            world.Add<scene::RayVisibility>(holds);
            body.held.push_back(holds);
        }
    }
    world.Add<Body>(player, std::move(body));
    return {};
}

void UpdateFirstPersonBody(scene::Scene& scene, ecs::Entity playerEntity, const std::array<ArmSource, 2>& sources,
                           float delta) {
    ecs::World& world = scene.World();
    Body* body = world.TryGet<Body>(playerEntity);
    if (body == nullptr || delta <= 0.0f) {
        return;
    }
    const auto& player = world.Get<sandbox::Player>(playerEntity);
    auto* animator = world.TryGet<animation::Animator>(body->model);
    auto* placed = world.TryGet<ecs::LocalTransform>(body->model);
    if (animator == nullptr || placed == nullptr) {
        return;
    }
    const float alpha = scene.FixedAlpha();
    const glm::vec3 feet = glm::mix(player.previousFeet, player.feet, alpha);
    const glm::vec3 carried = glm::mix(player.previousCarried, player.carried, alpha);
    if (!body->started) {
        body->lastFeet = feet;
        body->lastCarried = carried;
    }
    const scene::Climber* climber = game::OnLadder(world, playerEntity);

    // How she goes, as she faces: to her right and ahead.
    const glm::quat look = glm::angleAxis(player.yaw, math::kUp);
    const glm::vec3 moved = glm::inverse(look) * ((feet - body->lastFeet - (carried - body->lastCarried)) / delta);
    body->lastFeet = feet;
    body->lastCarried = carried;
    const glm::vec2 velocity = player.dead || climber != nullptr ? glm::vec2(0.0f) : glm::vec2(moved.x, -moved.z);
    body->velocity = glm::mix(velocity, body->velocity, std::exp(-12.0f * delta));
    if (glm::length(body->velocity) > kStill) {
        const LegsGo legs = LegsFor(body->velocity);
        body->backwards = legs.backwards;
        body->turn = glm::mix(legs.turn, body->turn, std::exp(-kTurnRate * delta));
    } else {
        body->turn *= std::exp(-kTurnRate * delta);
    }

    if (player.dead) {
        if (!body->dead) {
            body->dead = true;
            animator->Play("death", {.loop = false, .fade = 0.2f});
            animator->SetAdded({});
        }
    } else {
        if (body->dead) {
            body->dead = false;
            body->started = false;
        }
        Walk(*body, *animator, player, glm::mix(player.previousGait, player.gait, static_cast<double>(alpha)));
        Look(*body, *animator, player.pitch);
    }
    static_cast<void>(animator->TakeRootMotion()); // The capsule moves her.
    animator->SetGrounded(!player.dead && climber == nullptr);
    animator->SetCarried(carried);

    // On a ladder the climb has her (ADR-0240), at the size that its rungs are for.
    const float climbs = climber != nullptr ? climber->climb.Pose().weight : 0.0f;
    animation::ClimbPose climbing = climber != nullptr ? climber->climb.Pose() : animation::ClimbPose{.weight = 0.0f};
    if (climber != nullptr && player.grab.has_value() && player.grab->foot.has_value()) {
        // The foot that one of the dead has goes with its hands, and kicks (ADR-0243).
        const animation::Limb foot = *player.grab->foot;
        climbing.limbs[static_cast<std::size_t>(foot)].at +=
            player.grab->ankle - sandbox::AnkleOf(climber->climb, foot);
    }
    animator->SetClimb(climbing);
    const float scale = glm::mix(kScale, 1.0f, climbs);
    const float yaw = climber != nullptr ? player.climbFacing : player.yaw + body->turn;
    const glm::quat facing = glm::angleAxis(yaw, math::kUp);

    // Her eyes where she sees from: her feet are as far behind as her clips have her head ahead of them.
    if (!animator->ModelPose().empty() && !player.dead) {
        const glm::vec3 eyes =
            glm::vec3(animator->ModelPose()[body->headNode] * glm::vec4(body->eyesInHead, 1.0f)) * scale;
        glm::vec2 ahead(eyes.x, eyes.z);
        const float far = glm::length(ahead);
        ahead *= far > kFarthest ? kFarthest / far : 1.0f;
        // Her head comes forward as she looks down at herself, or she would see into her collar.
        ahead.y -= kLooksOver * glm::smoothstep(0.35f, 1.5f, -player.pitch);
        body->shift = body->started ? glm::mix(ahead, body->shift, std::exp(-kShiftRate * delta)) : ahead;
    }
    body->started = true;
    placed->translation = climber != nullptr ? player.feet : feet;
    placed->translation -= facing * glm::vec3(body->shift.x, 0.0f, body->shift.y) * (1.0f - climbs);
    placed->rotation = facing;
    placed->scale = glm::vec3(scale);

    if (auto* worn = world.TryGet<ecs::LocalTransform>(body->flashlight)) {
        worn->scale = glm::vec3(player.hasFlashlight ? 1.0f : 0.0f);
    }
    const bool hands = MoveArms(world, playerEntity, *body, *animator, sources, facing, delta);
    ShowBody(scene, playerEntity, *body, hands, sources.back().shown ? sources.back().model : ecs::Entity{});
}

} // namespace manor
