// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Actors.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "JsonTree.hpp"

namespace daidalos::scene {

namespace {

constexpr std::string_view kModule = "scene";

/// How fast someone gets to their pace and comes to a stop, in meters per second, per second.
constexpr float kSetsOff = 1.8f;
constexpr float kStops = 1.5f;
/// Below it they stand.
constexpr float kStill = 0.06f;
/// The most they turn, in radians per second, and how soon they are at it.
constexpr float kTurns = 2.6f;
constexpr float kTurnEases = 7.0f;
/// Turned away from the way by less than the first they walk as they turn; by more than the second they turn first.
constexpr float kWalksAt = 0.5f;
constexpr float kWaitsAt = 1.1f;
/// A pace over that many times the walk's own is the hurried one's.
constexpr float kHurries = 2.2f;

/// How far a head turns without the body, to a side and up or down; the eyes alone go that far, and the head leaves
/// that share of the rest to them.
constexpr glm::vec2 kHeadMost{1.25f, 0.65f};
constexpr float kEyesAlone = 0.1f;
constexpr float kHeadGoes = 0.85f;
/// How briskly a head follows its eyes: a critically damped spring's rate.
constexpr float kHeadSpring = 6.0f;
constexpr float kLookMost = 1.4f;

/// The wrist stays that share of a palm short of what the hand takes, and the thing is this near the palm once held.
constexpr float kPalm = 0.85f;
constexpr float kInPalm = 0.05f;
/// How far each joint of a closed finger bends, from the palm, and the thumb's.
constexpr std::array<float, 3> kFingerBends{0.75f, 0.85f, 0.5f};
constexpr std::array<float, 3> kThumbBends{0.25f, 0.3f, 0.35f};
/// A hand is never quite still: how far fingers open to take something, as a share of closing.
constexpr float kOpens = -0.12f;

struct Carried {
    std::size_t upper = 0;
    std::array<std::size_t, 2> chains{};
};

float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - (2.0f * t));
}

float Towards(float value, float target, float step) {
    return value + std::clamp(target - value, -step, step);
}

/// The turn about up from -Z to a direction.
float YawOf(const glm::vec3& direction) {
    return std::atan2(-direction.x, -direction.z);
}

glm::mat4 ParentToWorld(const ecs::World& world, ecs::Entity entity) {
    glm::mat4 place(1.0f);
    for (ecs::Entity node = world.Parent(entity); !node.IsNull(); node = world.Parent(node)) {
        if (const auto* local = world.TryGet<ecs::LocalTransform>(node)) {
            place = math::ToMatrix(*local) * place;
        }
    }
    return place;
}

glm::mat4 ToWorld(const ecs::World& world, ecs::Entity entity) {
    const auto* local = world.TryGet<ecs::LocalTransform>(entity);
    return ParentToWorld(world, entity) * (local != nullptr ? math::ToMatrix(*local) : glm::mat4(1.0f));
}

glm::quat RotationOf(const glm::mat4& matrix) {
    return glm::normalize(
        glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                                 glm::normalize(glm::vec3(matrix[2])))));
}

/// Puts an entity at a place of the world, whatever it hangs from, at its own size.
void SetPlace(ecs::World& world, ecs::Entity entity, const glm::vec3& position, const glm::quat& rotation) {
    auto* local = world.TryGet<ecs::LocalTransform>(entity);
    if (local == nullptr) {
        return;
    }
    const glm::mat4 parent = ParentToWorld(world, entity);
    local->translation = glm::vec3(glm::inverse(parent) * glm::vec4(position, 1.0f));
    local->rotation = glm::normalize(glm::inverse(RotationOf(parent)) * rotation);
}

std::optional<std::uint32_t> NodeOf(const animation::ClipSet& clips, const std::string& name) {
    const auto found = std::ranges::find(clips.names, name);
    return found != clips.names.end()
               ? std::optional(static_cast<std::uint32_t>(std::distance(clips.names.begin(), found)))
               : std::nullopt;
}

std::vector<glm::mat4> RestPose(const animation::ClipSet& clips) {
    std::vector<glm::mat4> rest(clips.restPose.size());
    animation::ModelSpace(clips.restPose, clips.parents, rest);
    return rest;
}

} // namespace

std::string ActorRig::Bone(std::string_view name) const {
    const auto found = bones.find(name);
    return found != bones.end() ? found->second : std::string(name);
}

core::Result<ActorRig> ParseActor(std::string_view json, std::string_view name) {
    DAI_TRY_ASSIGN(const detail::Json root, detail::ParseJson(json, name));
    const auto invalid = [&name](std::string_view key, std::string_view what) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, std::format("{}: \"{}\" {}", name, key, what));
    };
    const auto* object = std::get_if<detail::JsonObject>(&root.value);
    if (object == nullptr) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, std::format("{}: must be an object", name));
    }
    ActorRig rig;
    for (const auto& [key, value] : *object) {
        if (key == "bones") {
            const auto* bones = std::get_if<detail::JsonObject>(&value.value);
            if (bones == nullptr) {
                return invalid(key, "must be an object");
            }
            for (const auto& [bone, given] : *bones) {
                const auto* text = std::get_if<std::string>(&given.value);
                if (text == nullptr) {
                    return invalid(bone, "must be the name of a bone");
                }
                rig.bones.emplace(bone, *text);
            }
            continue;
        }
        std::string* field = key == "stand"   ? &rig.stand
                             : key == "walk"  ? &rig.walk
                             : key == "hurry" ? &rig.hurry
                             : key == "face"  ? &rig.face
                                              : nullptr;
        const auto* text = std::get_if<std::string>(&value.value);
        if (field == nullptr || text == nullptr) {
            return invalid(key, field == nullptr ? "is not a known key" : "must be a string");
        }
        *field = *text;
    }
    return rig;
}

std::vector<glm::vec3> RoundCorners(std::span<const glm::vec3> corners, float cut) {
    std::vector<glm::vec3> way;
    for (const glm::vec3& corner : corners) {
        if (way.empty() || glm::distance(way.back(), corner) > 1e-3f) {
            way.push_back(corner);
        }
    }
    if (way.size() < 3) {
        return way;
    }
    // Each corner is a curve from the last stretch to the next one: both its ends as far from the corner, so that two
    // neighbours never overlap.
    constexpr int kPieces = 8;
    std::vector<glm::vec3> round{way.front()};
    for (std::size_t index = 1; index + 1 < way.size(); ++index) {
        const glm::vec3 before = way[index - 1] - way[index];
        const glm::vec3 after = way[index + 1] - way[index];
        const float reach = std::min({2.0f * cut, glm::length(before) * 0.5f, glm::length(after) * 0.5f});
        const glm::vec3 from = way[index] + (glm::normalize(before) * reach);
        const glm::vec3 to = way[index] + (glm::normalize(after) * reach);
        for (int piece = 0; piece <= kPieces; ++piece) {
            const float t = static_cast<float>(piece) / kPieces;
            const glm::vec3 point = glm::mix(glm::mix(from, way[index], t), glm::mix(way[index], to, t), t);
            if (glm::distance(round.back(), point) > 1e-3f) {
                round.push_back(point);
            }
        }
    }
    if (glm::distance(round.back(), way.back()) > 1e-3f) {
        round.push_back(way.back());
    }
    return round;
}

std::optional<Actor> Actor::Make(ecs::World& world, ecs::Entity entity, ecs::Entity model, const ActorRig& rig,
                                 std::uint32_t seed) {
    auto* animator = world.TryGet<animation::Animator>(model);
    if (animator == nullptr || !world.Has<ecs::LocalTransform>(entity)) {
        return std::nullopt;
    }
    const animation::ClipSet& clips = animator->Clips();
    if (!clips.Find(rig.stand) || !clips.Find(rig.walk) || clips.parents.size() != clips.restPose.size()) {
        return std::nullopt;
    }
    Actor actor;
    actor.m_entity = entity;
    actor.m_model = model;
    actor.m_rig = rig;

    const auto leg = [&rig](std::string_view side) {
        return animation::LegNames{rig.Bone(std::format("thigh_{}", side)), rig.Bone(std::format("calf_{}", side)),
                                   rig.Bone(std::format("foot_{}", side)), rig.Bone(std::format("ball_{}", side))};
    };
    const auto arm = [&rig](std::string_view side) {
        return animation::ArmNames{rig.Bone(std::format("clavicle_{}", side)),
                                   rig.Bone(std::format("upperarm_{}", side)),
                                   rig.Bone(std::format("lowerarm_{}", side)), rig.Bone(std::format("hand_{}", side))};
    };
    const std::array<std::string, 3> spine{rig.Bone("spine_01"), rig.Bone("spine_02"), rig.Bone("spine_03")};
    const std::string neck = rig.Bone("neck_01");
    const std::string head = rig.Bone("head");
    // One that the game moves has its feet and its life already, as the game wants them.
    if (animator->Feet() == nullptr) {
        if (!animator->SetRootMotion(rig.Bone("Root")) || !animator->SetFootwork({.legs = {leg("l"), leg("r")},
                                                                                  .pelvis = rig.Bone("pelvis"),
                                                                                  .walk = rig.walk,
                                                                                  .hurry = rig.hurry,
                                                                                  .stands = {rig.stand}})) {
            return std::nullopt;
        }
        const glm::vec3 forward = animator->Feet()->TheWalk().forward;
        const std::array<std::pair<std::string, float>, 4> chain{
            {{spine[1], 0.06f}, {spine[2], 0.14f}, {neck, 0.45f}, {head, 1.0f}}};
        if (!animator->SetLookChainFacing(chain, forward, kLookMost)) {
            return std::nullopt;
        }
        static_cast<void>(animator->SetLiveliness({.chest = {spine.begin(), spine.end()},
                                                   .neck = neck,
                                                   .head = head,
                                                   .arms = {arm("l"), arm("r")},
                                                   .forward = forward,
                                                   .uneven = {rig.stand},
                                                   .seed = seed}));
    }
    actor.m_forward = animator->Feet()->TheWalk().forward;
    const std::vector<glm::mat4> rest = RestPose(clips);
    const std::optional<std::uint32_t> headNode = NodeOf(clips, head);
    if (!headNode) {
        return std::nullopt;
    }
    actor.m_headNode = *headNode;
    actor.m_headForward = glm::normalize(glm::inverse(glm::mat3(rest[*headNode])) * actor.m_forward);

    // A model that acts again has its layer and its arms from the first time.
    const auto* carried = world.TryGet<Carried>(model);
    Carried made = carried != nullptr ? *carried : Carried{};
    if (carried == nullptr) {
        made.upper = animator->AddLayer({.roots = {spine[1]}});
        animator->SetLayerWeight(made.upper, 0.0f, 0.0f);
    }
    actor.m_upper = made.upper;
    for (std::size_t side = 0; side < 2; ++side) {
        Arm& own = actor.m_arms[side];
        const std::string_view end = side == 0 ? "l" : "r";
        const animation::ArmNames names = arm(end);
        if (carried == nullptr) {
            const std::optional<std::size_t> chain = animator->AddTwoBoneIk(names.upper, names.lower, names.hand);
            if (!chain) {
                return std::nullopt;
            }
            made.chains[side] = *chain;
        }
        own.chain = made.chains[side];
        own.elbow = *NodeOf(clips, names.lower);
        own.hand = *NodeOf(clips, names.hand);
        constexpr std::array<std::string_view, 5> kFingers{"thumb", "index", "middle", "ring", "pinky"};
        for (std::size_t finger = 0; finger < kFingers.size(); ++finger) {
            for (std::size_t joint = 0; joint < 3; ++joint) {
                // A hand without fingers of its own closes none.
                own.fingers[finger][joint] =
                    NodeOf(clips, rig.Bone(std::format("{}_0{}_{}", kFingers[finger], joint + 1, end)))
                        .value_or(own.hand);
            }
        }
    }
    if (carried == nullptr) {
        world.Add<Carried>(model, made);
    }

    // How it stands now.
    const glm::mat4 placed = ToWorld(world, entity);
    const glm::quat turned = RotationOf(placed);
    const glm::vec3 faces = RotationOf(ToWorld(world, model)) * actor.m_forward;
    actor.m_feet = glm::vec3(placed[3]);
    actor.m_yaw = YawOf(faces);
    actor.m_upright = glm::inverse(glm::angleAxis(actor.m_yaw, math::kUp)) * turned;
    actor.m_head = actor.m_feet + glm::vec3(rest[*headNode][3]);
    static_cast<void>(animator->Play(rig.stand, {.fade = 0.3f}));
    return actor;
}

bool Actor::Play(const ecs::World& world, const Playing& playing) {
    const auto* animator = world.TryGet<animation::Animator>(m_model);
    if (animator == nullptr) {
        return false;
    }
    if (playing.clip.empty()) {
        // What is played ends, as a clip at its end.
        for (std::optional<Playing>* own : {&m_plays, &m_playsUpper}) {
            if (own->has_value()) {
                (*own)->blend = playing.blend;
                (*own)->loop = false;
                (*own)->hold = false;
            }
        }
        m_playsFor = 0.0f;
        m_upperFor = 0.0f;
        return true;
    }
    const std::optional<std::size_t> clip = animator->Clips().Find(playing.clip);
    if (!clip) {
        return false;
    }
    const float seconds = animator->Clips().clips[*clip].duration / std::max(playing.speed, 0.01f);
    (playing.upper ? m_playsUpper : m_plays) = playing;
    (playing.upper ? m_upperFor : m_playsFor) = std::max(seconds - playing.blend, 0.01f);
    if (!playing.upper) {
        m_way.clear();
        m_goes.reset();
        m_speed = 0.0f;
    }
    // Started by the next Update, which has the animator to change.
    (playing.upper ? m_upperStarts : m_starts) = true;
    return true;
}

void Actor::WalkTo(const glm::vec3& place, float pace) {
    m_goes = place;
    m_pace = pace;
    m_turning.reset();
    m_plays.reset();
}

void Actor::Say(std::shared_ptr<const animation::LipTrack> lips, float seconds, std::string expression) {
    m_lips = std::move(lips);
    m_speaks = std::max(seconds, 0.01f);
    m_saidWith = std::move(expression);
    m_faceChanges = true;
}

void Actor::Hush() {
    m_lips = nullptr;
    m_speaks = 0.0f;
    m_saidWith.clear();
    m_faceChanges = true;
}

void Actor::Wear(std::string expression, float amount, float seconds) {
    m_expression = std::move(expression);
    m_wears = amount;
    m_wearsIn = seconds;
    m_faceChanges = true;
}

void Actor::Take(Hand hand, ecs::Entity thing, float seconds) {
    Arm& arm = m_arms[static_cast<std::size_t>(hand)];
    arm.does = Arm::Does::Reaches;
    arm.thing = thing;
    arm.time = 0.0f;
    arm.seconds = std::max(seconds, 0.05f);
}

void Actor::Put(Hand hand, const glm::vec3& place, float seconds) {
    Arm& arm = m_arms[static_cast<std::size_t>(hand)];
    if (arm.does == Arm::Does::Nothing) {
        return;
    }
    arm.does = Arm::Does::Puts;
    arm.place = place;
    arm.time = 0.0f;
    arm.seconds = std::max(seconds, 0.05f);
}

ecs::Entity Actor::Holds(Hand hand) const {
    const Arm& arm = m_arms[static_cast<std::size_t>(hand)];
    return arm.does == Arm::Does::Has || arm.does == Arm::Does::Puts ? arm.thing : ecs::Entity{};
}

bool Actor::Busy() const {
    const auto plays = [](const std::optional<Playing>& playing) {
        return playing.has_value() && !playing->loop && !playing->hold;
    };
    return Walks() || m_turning.has_value() || Speaks() || plays(m_plays) || plays(m_playsUpper) ||
           std::ranges::any_of(m_arms, [](const Arm& arm) {
               return arm.does == Arm::Does::Reaches || arm.does == Arm::Does::Puts || arm.weight > 0.0f;
           });
}

math::Transform Actor::Feet() const {
    return {.translation = m_feet, .rotation = glm::angleAxis(m_yaw, math::kUp)};
}

void Actor::PutAt(ecs::World& world, const math::Transform& feet) {
    m_way.clear();
    m_goes.reset();
    m_speed = 0.0f;
    m_feet = feet.translation;
    m_yaw = YawOf(feet.rotation * math::kForward);
    Place(world);
}

void Actor::Place(ecs::World& world) const {
    SetPlace(world, m_entity, m_feet, glm::angleAxis(m_yaw, math::kUp) * m_upright);
}

glm::mat4 Actor::ModelToWorld(const ecs::World& world) const {
    return ToWorld(world, m_model);
}

std::optional<glm::vec3> Actor::PointOf(const ecs::World& world, const Aim& aim) const {
    if (aim.entity.IsNull()) {
        return aim.point;
    }
    if (!world.IsAlive(aim.entity)) {
        return std::nullopt;
    }
    if (const auto* other = world.TryGet<Actor>(aim.entity)) {
        return other->Head();
    }
    return glm::vec3(ToWorld(world, aim.entity)[3]);
}

void Actor::Go(const ecs::World& world, float delta, const Around& around) {
    if (m_goes.has_value()) {
        std::vector<glm::vec3> corners;
        if (around.way) {
            corners = around.way(m_feet, *m_goes);
        }
        if (corners.size() < 2) {
            corners = {m_feet, *m_goes};
        }
        corners.front() = m_feet;
        // The last corner is where the scene wants it, and not the nearest point of a mesh.
        if (glm::distance(corners.back(), *m_goes) < 0.5f) {
            corners.back() = *m_goes;
        }
        m_goes.reset();
        m_way = RoundCorners(corners);
        m_lengths.assign(1, 0.0f);
        for (std::size_t index = 1; index < m_way.size(); ++index) {
            m_lengths.push_back(m_lengths.back() + glm::distance(m_way[index - 1], m_way[index]));
        }
        m_along = 0.0f;
        const auto* animator = world.TryGet<animation::Animator>(m_model);
        const float walks = animator->Feet()->SpeedOf(m_rig.walk);
        if (m_pace <= 0.0f) {
            m_pace = walks > 0.0f ? walks : 1.0f;
        }
        m_hurries = !m_rig.hurry.empty() && m_pace > walks * kHurries ? 1.0f : 0.0f;
        if (m_way.size() < 2) {
            m_way.clear();
        }
    }
    if (m_way.empty()) {
        m_speed = 0.0f;
        return;
    }
    const auto at = [this](float along) {
        std::size_t index = 1;
        while (index + 1 < m_way.size() && m_lengths[index] < along) {
            ++index;
        }
        const float span = m_lengths[index] - m_lengths[index - 1];
        return glm::mix(m_way[index - 1], m_way[index],
                        std::clamp((along - m_lengths[index - 1]) / std::max(span, 1e-5f), 0.0f, 1.0f));
    };
    const float length = m_lengths.back();
    // It looks a little ahead of its feet, and straight on at the end.
    const float ahead = std::min(0.35f, length);
    const float from = std::min(m_along, length - ahead);
    const glm::vec3 way = at(from + ahead) - at(from);
    const float away = std::remainder(YawOf(way) - m_yaw, glm::two_pi<float>());
    m_turnRate = Towards(m_turnRate, std::clamp(away * 5.0f, -kTurns, kTurns), kTurns * kTurnEases * delta);
    m_yaw += m_turnRate * delta;
    const float goes = 1.0f - std::clamp((std::abs(away) - kWalksAt) / (kWaitsAt - kWalksAt), 0.0f, 1.0f);
    const float left = length - m_along;
    const float wanted = std::min(m_pace * goes, std::max(std::sqrt(2.0f * kStops * left), kStill * 2.0f));
    // Off at a walk, and at a run as soon as a runner is.
    const float quick = std::max(m_pace, 1.0f);
    m_speed = Towards(m_speed, wanted, (wanted > m_speed ? kSetsOff * quick : kStops * 2.5f * quick) * delta);
    m_along = std::min(m_along + (m_speed * delta), length);
    const glm::vec3 now = at(m_along);
    // The way is as high as the mesh has it, near the ground and not on it.
    m_feet = {now.x, around.ground ? m_feet.y : glm::mix(now.y, m_feet.y, std::exp(-10.0f * delta)), now.z};
    if (length - m_along < 0.004f) {
        m_way.clear();
        m_speed = 0.0f;
    }
}

void Actor::Turn(const ecs::World& world, float delta) {
    if (!m_turning.has_value() || Walks()) {
        if (!Walks()) {
            m_turnRate = 0.0f;
        }
        return;
    }
    const std::optional<glm::vec3> point = PointOf(world, *m_turning);
    const glm::vec2 flat = point.has_value() ? glm::vec2(point->x - m_feet.x, point->z - m_feet.z) : glm::vec2(0.0f);
    if (glm::length(flat) < 0.05f) {
        m_turning.reset();
        return;
    }
    const float away = std::remainder(YawOf({flat.x, 0.0f, flat.y}) - m_yaw, glm::two_pi<float>());
    m_turnRate = Towards(m_turnRate, std::clamp(away * 4.0f, -kTurns, kTurns), kTurns * kTurnEases * delta);
    m_yaw += m_turnRate * delta;
    if (std::abs(away) < 0.01f) {
        m_turning.reset();
    }
}

void Actor::Move(ecs::World& world, animation::Animator& animator, float delta, const Around& around) {
    Go(world, delta, around);
    Turn(world, delta);
    const glm::vec3 travel = animator.TakeRootMotion().translation;
    if (m_speed > kStill) {
        static_cast<void>(animator.Play(m_hurries > 0.0f ? m_rig.hurry : m_rig.walk, {.fade = 0.3f}));
    } else if (!m_plays.has_value()) {
        static_cast<void>(animator.Play(m_rig.stand, {.fade = 0.35f}));
    } else {
        // A clip that goes somewhere takes it along.
        const glm::vec3 gone = RotationOf(ModelToWorld(world)) * travel;
        m_feet += glm::vec3(gone.x, 0.0f, gone.z);
        static_cast<void>(animator.Play(m_plays->clip, {.loop = m_plays->loop,
                                                        .speed = m_plays->speed,
                                                        .fade = m_plays->blend,
                                                        .restart = std::exchange(m_starts, false)}));
        m_playsFor -= delta;
        if (!m_plays->loop && !m_plays->hold && m_playsFor <= 0.0f) {
            static_cast<void>(animator.Play(m_rig.stand, {.fade = m_plays->blend}));
            m_plays.reset();
        }
    }
    if (m_playsUpper.has_value()) {
        static_cast<void>(animator.Play(m_playsUpper->clip,
                                        {.loop = m_playsUpper->loop,
                                         .speed = m_playsUpper->speed,
                                         .fade = m_playsUpper->blend,
                                         .restart = std::exchange(m_upperStarts, false)},
                                        m_upper));
        animator.SetLayerWeight(m_upper, 1.0f, m_playsUpper->blend);
        m_upperFor -= delta;
        if (!m_playsUpper->loop && !m_playsUpper->hold && m_upperFor <= 0.0f) {
            animator.SetLayerWeight(m_upper, 0.0f, m_playsUpper->blend);
            m_playsUpper.reset();
        }
    }
    if (around.ground) {
        // On the ground that is there: a step is taken over a few frames, as a body does.
        if (const std::optional<animation::Ground> ground = around.ground(m_feet + (math::kUp * 0.6f), 1.2f)) {
            m_feet.y = glm::mix(ground->height, m_feet.y, std::exp(-14.0f * delta));
        }
    }
    Place(world);
}

void Actor::Gaze(const ecs::World& world, animation::Animator& animator, animation::Face* face, float delta) {
    const glm::mat4 place = ModelToWorld(world);
    const std::span<const glm::mat4> pose = animator.ModelPose();
    glm::vec3 faces = RotationOf(place) * m_forward;
    if (m_headNode < pose.size()) {
        const glm::mat4 head = place * pose[m_headNode];
        m_head = glm::vec3(head[3]);
        faces = RotationOf(head) * m_headForward;
    }
    const auto angles = [this](const glm::vec3& direction) {
        const float flat = glm::length(glm::vec2(direction.x, direction.z));
        return glm::vec2(std::remainder(YawOf(direction) - m_yaw, glm::two_pi<float>()), std::atan2(direction.y, flat));
    };
    const std::optional<glm::vec3> point = m_looking.has_value() ? PointOf(world, *m_looking) : std::nullopt;
    glm::vec2 wanted(0.0f);
    if (point.has_value() && glm::distance(*point, m_head) > 0.05f) {
        wanted = angles(*point - m_head);
        // Something behind is looked for over the shoulder it was last seen over.
        if (std::abs(wanted.x) > 2.4f && m_headAt.x * wanted.x < 0.0f) {
            wanted.x = std::copysign(kHeadMost.x, m_headAt.x);
        }
    }
    const float far = glm::length(wanted);
    const glm::vec2 head = far > kEyesAlone
                               ? glm::clamp(wanted * ((far - kEyesAlone) / far) * kHeadGoes, -kHeadMost, kHeadMost)
                               : glm::vec2(0.0f);
    // The spring's own solution, which holds at any frame rate.
    const glm::vec2 away = m_headAt - head;
    const glm::vec2 gone = (m_headRate + (away * kHeadSpring)) * delta;
    const float left = std::exp(-kHeadSpring * delta);
    m_headRate = (m_headRate - (gone * kHeadSpring)) * left;
    m_headAt = head + ((away + gone) * left);
    m_looks = Towards(m_looks, point.has_value() ? 1.0f : 0.0f, delta / 0.6f);
    const glm::vec3 direction{-std::sin(m_yaw + m_headAt.x) * std::cos(m_headAt.y), std::sin(m_headAt.y),
                              -std::cos(m_yaw + m_headAt.x) * std::cos(m_headAt.y)};
    animator.SetLookTarget(m_head + (direction * 4.0f), Smooth(m_looks));
    if (face == nullptr) {
        return;
    }
    // The eyes are there at once, and give back to the head what it takes over.
    const glm::vec2 turned = angles(faces);
    face->LookAt(point.has_value() ? glm::clamp(wanted - turned, glm::vec2(-0.6f), glm::vec2(0.6f)) : glm::vec2(0.0f));
    if (m_speaks > 0.0f) {
        m_speaks -= delta;
        if (m_speaks <= 0.0f) {
            Hush();
        }
    }
    if (std::exchange(m_faceChanges, false)) {
        const std::string& worn = m_saidWith.empty() ? m_expression : m_saidWith;
        if (worn.empty()) {
            face->Wear(std::span<const animation::Worn>{}, m_wearsIn);
        } else {
            face->Wear(std::array{animation::Worn{worn, m_saidWith.empty() ? m_wears : 1.0f}}, m_wearsIn);
        }
        if (m_lips != nullptr) {
            face->Say(std::exchange(m_lips, nullptr));
        } else if (m_speaks <= 0.0f) {
            face->Hush();
        }
    }
}

void Actor::Reach(ecs::World& world, animation::Animator& animator, float delta) {
    const glm::mat4 place = ModelToWorld(world);
    const std::span<const glm::mat4> pose = animator.ModelPose();
    if (pose.empty()) {
        return;
    }
    std::vector<animation::AddedTurn> bends;
    for (Arm& arm : m_arms) {
        if (arm.thing.IsNull() && arm.weight <= 0.0f && arm.closed == 0.0f) {
            animator.SetIkTarget(arm.chain, {}, {}, 0.0f);
            continue;
        }
        const glm::vec3 wrist = glm::vec3(place * pose[arm.hand][3]);
        const glm::vec3 knuckle = glm::vec3(place * pose[arm.fingers[2][0]][3]);
        arm.time += delta;
        const float share = Smooth(arm.time / arm.seconds);
        float closes = 0.0f;
        if (arm.does == Arm::Does::Reaches) {
            if (!world.IsAlive(arm.thing)) {
                arm.does = Arm::Does::Nothing;
                arm.thing = {};
            } else {
                arm.reached = glm::vec3(ToWorld(world, arm.thing)[3]) - ((knuckle - wrist) * kPalm);
                arm.weight = std::max(arm.weight, share);
                // The hand opens on its way, and closes as it gets there.
                closes = arm.time < arm.seconds * 0.75f ? kOpens : 1.0f;
            }
        } else if (arm.does == Arm::Does::Puts) {
            if (!world.IsAlive(arm.thing)) {
                arm.does = Arm::Does::Nothing;
                arm.thing = {};
            } else {
                arm.reached = arm.place - (RotationOf(place * pose[arm.hand]) * arm.held.translation);
                arm.weight = share;
                closes = 1.0f;
            }
        } else {
            arm.weight = std::max(arm.weight - (delta / arm.seconds), 0.0f);
            closes = arm.does == Arm::Does::Has ? 1.0f : 0.0f;
        }
        arm.closed = glm::mix(closes, arm.closed, std::exp(-9.0f * delta));
        if (closes == 0.0f && std::abs(arm.closed) < 0.01f) {
            arm.closed = 0.0f;
        }
        // The elbow stays on the side it is on, and hangs.
        const glm::vec3 elbow = glm::vec3(place * animator.AnimatedModelPose()[arm.elbow][3]);
        animator.SetIkTarget(
            arm.chain, arm.reached, elbow - (math::kUp * 0.25f),
            arm.does == Arm::Does::Nothing || arm.does == Arm::Does::Has ? Smooth(arm.weight) : arm.weight, 0.06f);
        // The fingers bend towards the palm, which is on the thumb's side of the hand.
        const auto at = [&pose](std::uint32_t node) { return glm::vec3(pose[node][3]); };
        const glm::vec3 along = at(arm.fingers[2][0]) - at(arm.hand);
        const glm::vec3 across = at(arm.fingers[1][0]) - at(arm.fingers[4][0]);
        glm::vec3 palm = glm::cross(along, across);
        if (glm::length(palm) < 1e-6f) {
            continue;
        }
        palm = glm::normalize(palm);
        const glm::vec3 thumb = at(arm.fingers[0][2]) - at(arm.hand);
        palm *= glm::dot(thumb, palm) < 0.0f ? -1.0f : 1.0f;
        for (std::size_t finger = 0; finger < arm.fingers.size(); ++finger) {
            for (std::size_t joint = 0; joint < 3; ++joint) {
                const std::uint32_t node = arm.fingers[finger][joint];
                if (node == arm.hand) {
                    continue;
                }
                const std::uint32_t next = joint < 2 ? arm.fingers[finger][joint + 1] : node;
                const glm::vec3 bone = joint < 2 ? at(next) - at(node) : at(node) - at(arm.fingers[finger][joint - 1]);
                const glm::vec3 axis = finger == 0 ? glm::cross(bone, palm) : glm::cross(along, palm);
                if (glm::length(axis) < 1e-6f) {
                    continue;
                }
                const float bend = (finger == 0 ? kThumbBends : kFingerBends)[joint] * arm.closed;
                bends.push_back({.node = node, .turn = glm::angleAxis(bend, glm::normalize(axis))});
            }
        }
    }
    animator.SetAdded(std::move(bends));
}

void Actor::LetGo(ecs::World& world, Arm& arm, const Around& around) {
    SetPlace(world, arm.thing, arm.place, glm::angleAxis(m_yaw, math::kUp) * arm.stood);
    if (const auto* body = world.TryGet<RigidBody>(arm.thing); body != nullptr && around.physics != nullptr) {
        around.physics->SetBodyTransform(body->body, arm.place, glm::angleAxis(m_yaw, math::kUp) * arm.stood);
        around.physics->SetBodyVelocity(body->body, {}, {});
    }
    arm.does = Arm::Does::Nothing;
    arm.thing = {};
}

void Actor::CarryThings(ecs::World& world, const Around& around) {
    const auto* animator = world.TryGet<animation::Animator>(m_model);
    if (animator == nullptr || animator->ModelPose().empty()) {
        return;
    }
    const glm::mat4 place = ModelToWorld(world);
    for (Arm& arm : m_arms) {
        if (arm.does == Arm::Does::Nothing || !world.IsAlive(arm.thing)) {
            continue;
        }
        const glm::mat4 hand = place * animator->ModelPose()[arm.hand];
        const glm::vec3 wrist(hand[3]);
        const glm::quat turned = RotationOf(hand);
        const glm::mat4 thing = ToWorld(world, arm.thing);
        if (arm.does == Arm::Does::Reaches) {
            if (arm.time < arm.seconds) {
                continue;
            }
            // The hand closes on it as it lies.
            arm.held.translation = glm::inverse(turned) * (glm::vec3(thing[3]) - wrist);
            arm.held.rotation = glm::inverse(turned) * RotationOf(thing);
            arm.stood = glm::inverse(glm::angleAxis(m_yaw, math::kUp)) * RotationOf(thing);
            arm.does = Arm::Does::Has;
            arm.weight = 1.0f;
        }
        // One that the hand did not quite reach comes to it.
        const glm::vec3 knuckle = glm::vec3(place * animator->ModelPose()[arm.fingers[2][0]][3]);
        const glm::vec3 palm = glm::inverse(turned) * ((knuckle - wrist) * kPalm);
        const glm::vec3 off = arm.held.translation - palm;
        if (const float away = glm::length(off); away > kInPalm) {
            arm.held.translation = palm + (off * (std::max(kInPalm, away * 0.9f) / away));
        }
        glm::vec3 at = wrist + (turned * arm.held.translation);
        glm::quat stands = turned * arm.held.rotation;
        if (arm.does == Arm::Does::Puts) {
            const float share = Smooth(arm.time / arm.seconds);
            stands = glm::slerp(stands, glm::angleAxis(m_yaw, math::kUp) * arm.stood, share);
            at = glm::mix(at, arm.place, share * share);
            if (arm.time >= arm.seconds) {
                LetGo(world, arm, around);
                continue;
            }
        }
        SetPlace(world, arm.thing, at, stands);
        if (const auto* body = world.TryGet<RigidBody>(arm.thing); body != nullptr && around.physics != nullptr) {
            around.physics->SetBodyTransform(body->body, at, stands);
            around.physics->SetBodyVelocity(body->body, {}, {});
        }
    }
}

void Actor::Update(ecs::World& world, float delta, const Around& around) {
    auto* animator = world.TryGet<animation::Animator>(m_model);
    if (animator == nullptr || delta <= 0.0f) {
        return;
    }
    Move(world, *animator, delta, around);
    Gaze(world, *animator, world.TryGet<animation::Face>(m_model), delta);
    Reach(world, *animator, delta);
}

void Actor::Finish(ecs::World& world, const Around& around) {
    if (m_goes.has_value()) {
        Go(world, 0.0f, around);
    }
    if (!m_way.empty()) {
        const glm::vec3 last = m_way.back() - m_way[m_way.size() - 2];
        m_yaw = YawOf(last);
        m_feet = m_way.back();
        m_way.clear();
    }
    m_speed = 0.0f;
    m_turnRate = 0.0f;
    if (m_turning.has_value()) {
        if (const std::optional<glm::vec3> point = PointOf(world, *m_turning);
            point.has_value() && glm::distance(glm::vec2(point->x, point->z), glm::vec2(m_feet.x, m_feet.z)) > 0.05f) {
            m_yaw = YawOf(*point - m_feet);
        }
        m_turning.reset();
    }
    Hush();
    if (m_plays.has_value() && !m_plays->loop && !m_plays->hold) {
        m_plays.reset();
    }
    if (m_playsUpper.has_value() && !m_playsUpper->loop && !m_playsUpper->hold) {
        m_playsUpper.reset();
        if (auto* animator = world.TryGet<animation::Animator>(m_model)) {
            animator->SetLayerWeight(m_upper, 0.0f, 0.0f);
        }
    }
    Place(world);
    for (Arm& arm : m_arms) {
        arm.time = arm.seconds;
        arm.weight = 0.0f;
        if (arm.does == Arm::Does::Puts && world.IsAlive(arm.thing)) {
            LetGo(world, arm, around);
        }
    }
}

void UpdateActors(ecs::World& world, float delta, const Around& around) {
    world.Each<Actor>([&](ecs::Entity, Actor& actor) { actor.Update(world, delta, around); });
}

void CarryThings(ecs::World& world, const Around& around) {
    world.Each<Actor>([&](ecs::Entity, Actor& actor) { actor.CarryThings(world, around); });
}

} // namespace daidalos::scene
