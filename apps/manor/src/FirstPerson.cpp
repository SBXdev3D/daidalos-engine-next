// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "FirstPerson.hpp"

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/scene/Components.hpp>

#include <game/world/HeavyThings.hpp>
#include <game/world/Ladders.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Actions.hpp"
#include "Combat.hpp"
#include "Controls.hpp"
#include "FirstPersonBody.hpp"
#include "HandReach.hpp"
#include "HandsOnLadder.hpp"

namespace manor {

using namespace daidalos;

namespace {

// The body (ADR-0177): a walk, and a run that is the manor's own.
constexpr float kWalkSpeed = 1.5f;
constexpr float kRunSpeed = 4.35f;
// The head in its steps, at a walk and at a run: meters up and down and to the side, degrees of roll and of nod.
constexpr float kWalkRise = 0.015f;
constexpr float kRunRise = 0.03f;
constexpr float kWalkSway = 0.009f;
constexpr float kRunSway = 0.015f;
constexpr float kWalkRoll = 0.4f;
constexpr float kRunRoll = 0.8f;
constexpr float kWalkNod = 0.22f;
constexpr float kRunNod = 0.55f;
// A fall under this speed lands unfelt: a stair's step down is one.
constexpr float kFeltLanding = 1.5f;
constexpr float kFeltDoor = 2.6f;
constexpr float kGlance = 0.13f;
constexpr float kGlanceRate = 5.0f;
// What her left hand goes to is on her right from here on, and the weapon is out of its way after so much more.
constexpr float kStraight = 0.05f;
constexpr float kCrosses = 0.25f;
constexpr glm::vec3 kGivesWay{0.07f, -0.17f, 0.04f};
constexpr glm::vec3 kGivesWayTurn{-0.30f, 0.0f, 0.0f};
// Aiming: slower on its feet and in its turns, the view drawn in, and how long held still steadies the hand.
constexpr float kAimWalk = 0.6f;
// With a door in her hand.
constexpr float kHoldingWalk = 0.6f;
constexpr float kAimZoom = 0.2f;
constexpr float kSteadyTime = 0.7f;
constexpr float kQuickTurnTime = 0.3f;
// Meters ahead of the eyes a wall starts to push the weapon back, and over which it does.
constexpr float kWallReach = 0.62f;
constexpr float kWallDepth = 0.3f;
// Meters from the eyes a cutscene's last picture may be for the view to come back from it, not cut.
constexpr float kHandoverReach = 6.0f;
// The eyes catch up with a stair's step as fast as a stair rises under the feet (its slope, 0.62, times the pace),
// so that stairs are a slope to the eye; faster the further behind they are, and at least this fast standing.
constexpr float kStairSlope = 0.62f;
constexpr float kStairGain = 5.0f;
constexpr float kStairLeast = 0.5f;
constexpr float kStairMost = 0.4f;
// Turns a second of the spring that settles the eyes into a stance.
constexpr float kStanceSpring = 2.3f;
// With hands on the weapon (ADR-0178), it is held at the hip a little higher and nearer the middle of the view,
// where more of them is seen. The hands' clips are made for this place (make_hands_clips_in_blender.py).
constexpr glm::vec3 kHandsOffset{-0.012f, 0.02f, 0.0f};
// And the rifle (ADR-0237), where its clips are made for.
constexpr glm::vec3 kRifleHandsOffset{-0.005f, -0.005f, 0.02f};
// In the space of the hands' left hand bone: across the palm from the last finger to the first.
constexpr glm::vec3 kBoneAcrossPalm{-0.0411f, 0.0208f, 0.0414f};
// What is told of the left hand in its bone's space, for the right one's.
constexpr glm::vec3 kOtherHand{-1.0f, 1.0f, 1.0f};
// With both hands on something heavy (ADR-0239): how fast the weapon goes down to be put away, and where to; and how
// she leans into it.
constexpr float kStowsIn = 0.22f;
constexpr glm::vec3 kStowed{0.05f, -0.30f, 0.10f};
constexpr glm::vec3 kPushLeans{0.0f, -0.10f, -0.10f};
constexpr float kPushLooks = 0.10f;
constexpr float kHeavesRate = 5.0f;
// Meters a bare arm comes up from, and that its shoulder goes ahead; how fast she leans, as a rate.
constexpr float kArmRises = 0.35f;
constexpr float kLeanRate = 9.0f;
// Meters she leans at most with one hand on a ladder.
constexpr float kLeansOnLadder = 0.35f;
constexpr float kLetsGoRate = 7.0f; // Of a ladder's rung, to look over her shoulder.
// And both shoulders go this far behind her view then, so that she does not see where her arms end.
constexpr float kShouldersAway = 0.30f;
// Tangents of half her view, to the side and upwards, on a wide screen.
constexpr glm::vec2 kSees{1.6f, 0.75f};
// How much of her body's tipping on a ladder her head takes.
constexpr float kHeadTips = 0.35f;
// Seconds the finger stays on the trigger after a shot from the hip.
constexpr float kFingerStays = 1.2f;
// On the rifle the hand leaves the trigger for the bolt, and is back so many seconds after the shot (its "fire" clip).
constexpr float kFingerLeaves = 0.13f;
constexpr float kFingerReturns = 1.22f;

float Smooth(float amount) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    return amount * amount * (3.0f - (2.0f * amount));
}

float Towards(float rate, float delta) {
    return 1.0f - std::exp(-rate * delta);
}

/// From -1 to 1, the same each run.
float Dice(std::uint32_t& seed) {
    seed ^= seed << 13U;
    seed ^= seed >> 17U;
    seed ^= seed << 5U;
    return (static_cast<float>(seed & 0xFFFFU) / 32767.5f) - 1.0f;
}

/// The first person's state, as a component of the player's entity.
struct Eyes {
    const input::InputState* input = nullptr;
    const input::ActionMap* actions = nullptr;
    bool holdAim = false;
    ViewState state;
    ViewOutput output;
    // From the fixed steps: how the body moves, what the frame has not yet been told, and the stairs.
    glm::vec3 velocity{0.0f};
    float lastVertical = 0.0f;
    bool grounded = true;
    float landed = 0.0f;
    bool jumped = false;
    // From the last frame.
    float lastYaw = 0.0f;
    float lastPitch = 0.0f;
    float lastSinceShot = 10.0f;
    float lastHurtTime = 0.0f;
    bool aiming = false;
    /// Radians of a quick turn still to turn.
    float turning = 0.0f;
    /// A cutscene's last picture, and the way back from it to the eyes.
    bool inCutscene = false;
    glm::vec3 handover{0.0f};
    float handoverYaw = 0.0f;
    float handoverPitch = 0.0f;
    float handoverTime = 0.0f;
    float handoverLength = 0.0f;
};

/// Her arm out to something, and how its hand is turned in the world.
struct PosedArm {
    ArmReach arm;
    glm::quat hand{1.0f, 0.0f, 0.0f, 0.0f};
};

/// The hands on a weapon (ADR-0178, ADR-0237): the model that has them, and the layer that plays the finger that fires
/// over what the rest of them do.
struct WeaponHands {
    sandbox::WeaponKind kind = sandbox::WeaponKind::Handgun;
    ecs::Entity model;
    std::size_t finger = 0;
    bool onTrigger = false;
    float lastSwitching = 10.0f;
    /// What her left hand reaches out with (ADR-0239): its arm, and the layer that shapes its fingers.
    std::optional<std::size_t> arm;
    std::size_t fingers = 0;
    std::string_view fingersDo;
    /// The nodes of the hand, of the shoulder, and of what the arm hangs on.
    std::uint32_t hand = 0;
    std::uint32_t shoulder = 0;
    std::uint32_t arms = 0;
    /// Her arm as the last frame had it out, as it was when it went on from there to something else, and the reach's
    /// seconds then.
    std::optional<PosedArm> posed;
    std::optional<PosedArm> was;
    float moving = 0.0f;
};

/// Those of the weapons that have some, as a component of the player's entity.
struct Hands {
    /// The way she leans to it, in the space of her body.
    glm::vec3 leanWay{0.0f};
    std::vector<WeaponHands> weapons;
    /// Her arms alone, seen only while one reaches out with no weapon in hand.
    WeaponHands bare;
    HandReach reach;
    /// Seconds the last frame's reach had still to go: more of them is another reach.
    float lastTouchesIn = 0.0f;
    std::optional<std::size_t> bareRight;
    /// How the bare arms' model is turned before her, and what each hand's fingers do on a ladder (ADR-0240).
    glm::quat bareTurn{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<std::string_view, 2> gripping;
    /// How far each hand lets go for a look over that shoulder, from 0 to 1.
    std::array<float, 2> letsGo{};
    /// Whether it pushes with the left one, and where its palm is. Its fingers, which then lie flat, and the nodes of
    /// that hand and that shoulder.
    std::size_t rightFingers = 0;
    std::uint32_t rightHand = 0;
    std::uint32_t rightShoulder = 0;
    /// How far down the weapon is on its way to be put away for both hands, from 0 to 1, and whether they had it put
    /// away, to draw it again.
    bool both = false;
    glm::vec3 palm{0.0f};
    float stows = 0.0f;
    bool putAway = false;
    /// How much she leans into it.
    float heaves = 0.0f;
    /// Meters she leans to it now.
    float lean = 0.0f;
    float glance = 0.0f;

    [[nodiscard]] bool On(sandbox::WeaponKind kind) const {
        return std::ranges::any_of(weapons, [kind](const WeaponHands& hands) { return hands.kind == kind; });
    }
};

/// What the game does not ask of the hands itself: the left hand that comes to a weapon drawn, and the finger, on the
/// trigger to fire and with the sights on the eye, along the frame the rest of the time.
void MoveHands(ecs::World& world, const sandbox::Player& player, WeaponHands& hands, bool shot, float aim) {
    animation::Animator* animator = world.TryGet<animation::Animator>(hands.model);
    if (animator == nullptr) {
        return;
    }
    const bool inHand = player.weapon == hands.kind && !player.dead && !player.holstered;
    if (inHand && player.switching < hands.lastSwitching) {
        animator->Play("draw", {.loop = false, .fade = 0.0f, .restart = true});
    }
    hands.lastSwitching = player.switching;
    if (shot && inHand) {
        animator->Play("finger_pull", {.loop = false, .fade = 0.0f, .restart = true}, hands.finger);
    }
    const bool works = hands.kind == sandbox::WeaponKind::Rifle && player.sinceShot > kFingerLeaves &&
                       player.sinceShot < kFingerReturns;
    const bool wanted = inHand && !player.reloading && !works && (aim > 0.4f || player.sinceShot < kFingerStays);
    if (wanted != hands.onTrigger) {
        hands.onTrigger = wanted;
        animator->SetLayerWeight(hands.finger, wanted ? 1.0f : 0.0f,
                                 wanted ? (shot ? 0.0f : 0.1f) : (works ? 0.1f : 0.3f));
    }
}

/// Gives a model of hands what a reach needs.
std::uint32_t NodeNamed(const std::vector<std::string>& names, std::string_view name) {
    return static_cast<std::uint32_t>(std::distance(names.begin(), std::ranges::find(names, name)));
}

void SetUpReach(animation::Animator& animator, WeaponHands& hands) {
    const std::vector<std::string>& names = animator.Clips().names;
    hands.hand = NodeNamed(names, "hand_l");
    hands.shoulder = NodeNamed(names, "upperarm_l");
    hands.arms = NodeNamed(names, "arms");
    if (std::max({hands.hand, hands.shoulder, hands.arms}) >= names.size()) {
        return;
    }
    hands.arm = animator.AddTwoBoneIk("upperarm_l", "lowerarm_l", "hand_l");
    hands.fingers =
        animator.AddLayer({.roots = {"thumb_01_l", "index_01_l", "middle_01_l", "ring_01_l", "pinky_01_l"}});
    animator.SetLayerWeight(hands.fingers, 0.0f, 0.0f);
}

glm::quat RotationOf(const glm::mat4& matrix) {
    return glm::normalize(
        glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                                 glm::normalize(glm::vec3(matrix[2])))));
}

/// The turn that has a hand's bone hold what is at a place in its space one way, its first finger's side another.
// How far a drawer's front is over the place where a hand goes in (open_furniture.py), and a door's edge past its knob.
constexpr float kInsideUnderTop = 0.04f;
constexpr float kEdgePastKnob = 0.04f;
// A hand that goes round a door does so at least this far below her eyes.
constexpr float kGoesBelow = 0.55f;
// How much less she leans to what is as high as her eyes.
constexpr float kKeepsBack = 0.15f;

glm::quat HandTurn(const glm::vec3& held, const glm::vec3& fingers, const glm::vec3& across, bool right = false) {
    const auto axes = [](const glm::vec3& along, const glm::vec3& side) {
        const glm::vec3 y = glm::normalize(along);
        const glm::vec3 x = glm::normalize(side - (y * glm::dot(side, y)));
        return glm::mat3(x, y, glm::cross(x, y));
    };
    return glm::normalize(glm::quat_cast(
        axes(fingers, across) * glm::transpose(axes(held, right ? kBoneAcrossPalm * kOtherHand : kBoneAcrossPalm))));
}

/// Her left arm on its way to what she uses, over whatever the model plays.
void PoseReach(ecs::World& world, WeaponHands& hands, const HandReach& reach, const glm::vec3& eyes,
               const glm::quat& look, std::vector<animation::TurnedNode> turned = {}) {
    animation::Animator* animator = world.TryGet<animation::Animator>(hands.model);
    if (animator == nullptr || !hands.arm.has_value()) {
        return;
    }
    const float weight = ReachWeight(reach.time);
    const auto* placed = world.TryGet<ecs::WorldTransform>(hands.model);
    if (placed != nullptr && std::abs(glm::determinant(glm::mat3(placed->matrix))) < 1e-9f) {
        placed = nullptr; // The hands of a weapon put away are shrunk to nothing: there is no turn to find in them.
    }
    const std::span<const glm::mat4> pose = animator->ModelPose();
    if (reach.Active() && placed != nullptr && !pose.empty()) {
        const glm::vec3 held = HeldAt(reach.touch, reach.knob);
        // Where the clip has it: its own reach moves it.
        const std::span<const glm::mat4> clip = animator->AnimatedModelPose();
        const glm::vec3 shoulder(placed->matrix * (clip.empty() ? pose : clip)[hands.shoulder][3]);
        ArmReach arm = reach.touch == Touch::Knob ? ReachKnob(reach, eyes, look)
                       : reach.touch == Touch::Rummage
                           ? ReachIn(reach, eyes, look)
                           : ReachFor(PlaceOf(reach), eyes, look, shoulder, glm::length(held), ShownOf(reach),
                                      reach.touch == Touch::Push ? reach.flat : glm::vec3(0.0f));
        glm::quat hand = HandTurn(held, arm.fingers, arm.across);
        if (reach.moving < hands.moving) {
            hands.was = hands.posed;
        }
        if (hands.was.has_value()) {
            arm = Between(hands.was->arm, arm, reach.moving / ArrivesIn(reach));
            hand =
                TurnedBetween(hands.was->hand, hand, glm::normalize(kBoneAcrossPalm), reach.moving / ArrivesIn(reach));
        }
        hands.posed = PosedArm{.arm = arm, .hand = hand};
        hands.moving = reach.moving;
        const bool bends = arm.shoulder.has_value();
        animator->SetIkTarget(*hands.arm, arm.wrist, arm.elbow, weight, bends ? 0.0f : kShoulderReaches, arm.shoulder);
        const glm::quat above = RotationOf(placed->matrix * pose[hands.arms]);
        turned.push_back({.node = hands.hand,
                          .against = hands.arms,
                          .rotation = glm::inverse(above) * hand,
                          .weight = weight,
                          // The forearm turns along, or the wrist would be wrung.
                          .shares = bends                        ? 0.6f
                                    : reach.touch == Touch::Push ? 0.75f
                                                                 : 0.0f});
        animator->SetTurned(std::move(turned));
    } else {
        animator->SetIkTarget(*hands.arm, {}, {}, 0.0f);
        animator->SetTurned({});
    }
    if (!reach.Active()) {
        hands.posed.reset();
        hands.was.reset();
        hands.moving = 0.0f;
        if (!hands.fingersDo.empty()) {
            hands.fingersDo = {};
            animator->SetLayerWeight(hands.fingers, 0.0f, 0.15f);
        }
        return;
    }
    if (const std::string_view fingers = FingersOf(reach); fingers != hands.fingersDo) {
        // From the weapon's grip they open as they leave it; then each clip begins about where the last ended.
        const bool loops = fingers.starts_with("reach_led");
        animator->Play(fingers,
                       {.loop = loops,
                        .fade = hands.fingersDo.empty()   ? 0.0f
                                : loops                   ? 0.3f
                                : fingers == "reach_feel" ? 0.15f
                                                          : 0.06f,
                        .restart = true},
                       hands.fingers);
        animator->SetLayerWeight(hands.fingers, 1.0f, 0.12f);
        hands.fingersDo = fingers;
    }
}

/// Her right arm, with the left on something heavy that both push: its palm goes to its own place on it. Returns how
/// her hand is turned.
std::vector<animation::TurnedNode> PoseRightArm(ecs::World& world, const Hands& hands, const HandReach& reach,
                                                const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look) {
    animation::Animator& animator = world.Get<animation::Animator>(hands.bare.model);
    const auto* placed = world.TryGet<ecs::WorldTransform>(hands.bare.model);
    const std::span<const glm::mat4> pose = animator.ModelPose();
    if (placed == nullptr || pose.empty()) {
        return {};
    }
    const float weight = ReachWeight(reach.time);
    const glm::vec3 held = HeldAt(Touch::Push) * kOtherHand;
    const std::span<const glm::mat4> clip = animator.AnimatedModelPose();
    const glm::vec3 shoulder(placed->matrix * (clip.empty() ? pose : clip)[hands.rightShoulder][3]);
    const ArmReach arm = ReachFor(place, eyes, look, shoulder, glm::length(held), 0.0f, reach.flat, true);
    animator.SetIkTarget(*hands.bareRight, arm.wrist, arm.elbow, 1.0f, kShoulderReaches);
    const glm::quat above = RotationOf(placed->matrix * pose[hands.bare.arms]);
    return {{.node = hands.rightHand,
             .against = hands.bare.arms,
             .rotation = glm::inverse(above) * HandTurn(held, arm.fingers, arm.across, true),
             .weight = weight}};
}

/// The weapon goes down and is put away while both her hands are on something heavy, and is drawn again after.
void StowForBothHands(sandbox::Player& player, Hands& hands, float delta) {
    if (!player.pushes.IsNull() || player.climbing) {
        if (!player.holstered) {
            hands.stows = std::min(hands.stows + (delta / kStowsIn), 1.0f);
            player.hold.offset += kStowed * Smooth(hands.stows);
            if (hands.stows >= 1.0f) {
                player.holstered = true;
                hands.putAway = true;
            }
        }
        return;
    }
    hands.stows = 0.0f;
    if (std::exchange(hands.putAway, false)) {
        sandbox::DrawWeapon(player);
    }
}

/// Both her hands on a ladder (ADR-0240): where the climb has them, whatever way she looks; the left one leaves it for
/// what she takes, and the one on the side she looks over her shoulder on lets go.
void PoseOnLadder(ecs::World& world, ecs::Entity playerEntity, const sandbox::Player& player, Hands& hands,
                  const animation::Climb& climb, const glm::quat& look, float delta) {
    auto* animator = world.TryGet<animation::Animator>(hands.bare.model);
    auto* placed = world.TryGet<ecs::LocalTransform>(hands.bare.model);
    const auto* seen = world.TryGet<ecs::LocalTransform>(playerEntity);
    if (animator == nullptr || placed == nullptr || seen == nullptr || !hands.bareRight.has_value() ||
        !hands.bare.arm.has_value() || animator->ModelPose().empty()) {
        return;
    }
    const std::span<const glm::mat4> pose = animator->ModelPose();
    const std::span<const glm::mat4> clip = animator->AnimatedModelPose();
    const std::span<const glm::mat4> still = clip.empty() ? pose : clip;
    // The arms hang on her body, not on her view: her shoulders are where the climb has them.
    const glm::quat back = BackOnLadder(climb.Pose());
    std::array<glm::vec3, 2> shoulders{ShoulderOnLadder(seen->translation, back, false),
                                       ShoulderOnLadder(seen->translation, back, true)};
    // Her arms end at the shoulder. Where she looks back at one, both are farther behind her view; where she
    // reaches for something, the shoulder is where it is for any other reach.
    const float takes = ReachWeight(hands.reach.time);
    const glm::vec3 facing = climb.Place().facing;
    float away = kShouldersAway * std::max(hands.letsGo[0], hands.letsGo[1]);
    for (const glm::vec3& shoulder : shoulders) {
        away = std::max(away, ShoulderAway(shoulder - seen->translation, seen->rotation, kSees) * (1.0f - takes));
    }
    const glm::vec3 moved = (glm::vec3(std::sin(player.yaw), 0.0f, std::cos(player.yaw)) * away) +
                            ((seen->translation + (look * kShoulder) - shoulders[0]) * takes);
    shoulders[0] += moved;
    shoulders[1] += moved;
    const glm::quat turn = back * hands.bareTurn;
    const glm::vec3 between =
        (glm::vec3(still[hands.bare.shoulder][3]) + glm::vec3(still[hands.rightShoulder][3])) * 0.5f;
    const glm::vec3 at = ((shoulders[0] + shoulders[1]) * 0.5f) - (turn * between);
    placed->rotation = glm::inverse(seen->rotation) * turn;
    placed->translation = glm::inverse(seen->rotation) * (at - seen->translation);
    placed->scale = glm::vec3(player.holstered ? 1.0f : 0.0f);

    const float angle = std::remainder(player.yaw - std::atan2(-facing.x, -facing.z), glm::two_pi<float>());
    const glm::quat above = glm::normalize(turn * RotationOf(pose[hands.bare.arms]));
    std::vector<animation::TurnedNode> turned;
    for (const bool right : {false, true}) {
        const auto side = static_cast<std::size_t>(right);
        animation::Grip grip = climb.Pose().limbs[side];
        const bool overIt = right ? angle < 0.0f : angle > 0.0f;
        hands.letsGo[side] = glm::mix(overIt && climb.Resting() ? game::OverShoulder(angle) : 0.0f, hands.letsGo[side],
                                      std::exp(-kLetsGoRate * delta));
        grip.weight *= 1.0f - hands.letsGo[side];
        const std::size_t ik = right ? *hands.bareRight : *hands.bare.arm;
        const std::size_t layer = right ? hands.rightFingers : hands.bare.fingers;
        ArmOnLadder arm = HoldLadder(grip, right, shoulders[side], back);
        std::string_view fingers = FingersOn(grip, right);
        if (!right && hands.reach.Active()) {
            // To what she takes, from the rung, and back to it.
            const glm::vec3 held = HeldAt(hands.reach.touch);
            const ArmReach reach = ReachFor(PlaceOf(hands.reach), seen->translation, look, shoulders[side],
                                            glm::length(held), ShownOf(hands.reach));
            arm.wrist = glm::mix(arm.wrist, reach.wrist, takes);
            arm.elbow = glm::mix(arm.elbow, reach.elbow, takes);
            arm.hand = glm::slerp(arm.hand, HandTurn(held, reach.fingers, reach.across), takes);
            fingers = takes > 0.15f ? FingersOf(hands.reach) : fingers;
        }
        animator->SetIkTarget(ik, arm.wrist, arm.elbow, 1.0f, kShoulderReaches);
        turned.push_back({.node = right ? hands.rightHand : hands.bare.hand,
                          .against = hands.bare.arms,
                          .rotation = glm::inverse(above) * arm.hand,
                          .weight = 1.0f,
                          .shares = 0.75f});
        if (fingers != hands.gripping[side]) {
            animator->Play(
                fingers, {.loop = false, .fade = hands.gripping[side].empty() ? 0.0f : 0.18f, .restart = true}, layer);
            animator->SetLayerWeight(layer, 1.0f, 0.1f);
            hands.gripping[side] = fingers;
        }
    }
    animator->SetTurned(std::move(turned));
    hands.bare.fingersDo = {};
}

/// Her arms as they were before the ladder.
void OffLadder(ecs::World& world, Hands& hands) {
    if (hands.gripping[0].empty()) {
        return;
    }
    hands.gripping = {};
    hands.letsGo = {};
    hands.reach.time = -1.0f;
    if (auto* animator = world.TryGet<animation::Animator>(hands.bare.model)) {
        animator->Play("reach_flat_r", {.loop = false, .fade = 0.0f}, hands.rightFingers);
        animator->SetLayerWeight(hands.rightFingers, 0.0f, 0.0f);
        animator->SetLayerWeight(hands.bare.fingers, 0.0f, 0.0f);
    }
    if (auto* placed = world.TryGet<ecs::LocalTransform>(hands.bare.model)) {
        placed->rotation = hands.bareTurn;
        placed->scale = glm::vec3(0.0f);
    }
}

/// Her hand goes with the drawer it opens, where this frame draws it, and lets it go as it comes to its end.
void FollowHandle(const ecs::World& world, const sandbox::Player& player, HandReach& reach, float delta) {
    const auto* furniture = world.TryGet<game::Searchable>(player.reaching->entity);
    if (furniture != nullptr && furniture->open.has_value()) {
        if (const auto handle = game::HandleAt(world, player.reaching->entity, *furniture->open, delta)) {
            reach.place = handle->place;
            reach.knob.out = handle->out;
        }
    }
    reach.swings += delta;
    if (player.opensIn <= kHandleLeaves) {
        LeaveKnob(reach, delta);
    }
}

/// What her arm goes past, into the furniture that she has opened: it may still be moving.
void FindWayIn(const ecs::World& world, const sandbox::Player& player, HandReach& reach, const glm::vec3& eyes) {
    const auto* furniture = world.TryGet<game::Searchable>(player.reaching->entity);
    if (furniture == nullptr || !furniture->open.has_value()) {
        reach.way = {};
        return;
    }
    const game::Opening& opening = furniture->openings[*furniture->open];
    const auto handle = game::HandleAt(world, player.reaching->entity, *furniture->open);
    if (!handle.has_value() || (reach.touch == Touch::Rummage && reach.moving > 2.0f * kHandArrives)) {
        return;
    }
    const bool drawer = game::Slides(opening, *handle);
    const bool lid = opening.grip == game::Grip::Lid;
    // A door turns about where its node is.
    const auto* hung = world.TryGet<ecs::WorldTransform>(world.Parent(opening.handle));
    const glm::vec3 hinge = hung != nullptr ? glm::vec3(hung->matrix[3]) : handle->place;
    const glm::vec3 wide = handle->place - hinge;
    reach.way = {.past = drawer || lid ? WayIn::Past::Front : WayIn::Past::Leaf,
                 .at = lid ? opening.place : handle->place,
                 .out = handle->out,
                 .top = lid ? opening.place.y : opening.inside.y + kInsideUnderTop,
                 .hinge = hinge,
                 .width = glm::length(glm::vec2(wide.x, wide.z)) + kEdgePastKnob,
                 .drops = std::max(0.5f * (handle->place.y + opening.inside.y) - eyes.y + kGoesBelow, 0.0f)};
}

/// Starts, moves and shows the hand that goes to what the action button is used on.
void UpdateReach(ecs::World& world, ecs::Entity playerEntity, sandbox::Player& player, Hands& hands,
                 const glm::vec3& eyes, const glm::quat& look, float delta, float alpha) {
    const float touchesIn = player.reaching.has_value() ? player.touchesIn : 0.0f;
    if (player.dead || player.grab.has_value()) {
        // Whatever it went for is forgotten.
        player.reaching.reset();
        player.handOn.reset();
        hands.reach.time = -1.0f;
    } else if (touchesIn > hands.lastTouchesIn) {
        ReachOn(hands.reach, player.reaching->place, TouchOf(*player.reaching));
        hands.reach.door =
            player.reaching->kind == game::UseKind::Open || player.reaching->kind == game::UseKind::Close;
        hands.reach.knob = player.reaching->knob.value_or(hands.reach.knob);
        hands.reach.way = {};
        const bool furniture = player.reaching->knob.has_value() && !hands.reach.door;
        hands.reach.shut = furniture ? hands.reach.knob.out : glm::vec3(0.0f);
    } else if (player.palms.has_value() && player.holstered) {
        // Both palms on something heavy; the right one goes with the left (PoseRightArm).
        if (!hands.reach.Active() || hands.reach.touch != Touch::Push) {
            ReachOn(hands.reach, player.palms->front(), Touch::Push);
        }
        hands.reach.door = true;
        hands.reach.place = player.palms->front();
        hands.reach.flat = -player.takenTo;
        hands.palm = player.palms->back();
        StepReach(hands.reach, delta, true);
        hands.both = true;
    } else if (player.handAlong.has_value()) {
        // On the door she opens, by its knob or with her palm for one that her body opens, her hand goes with it.
        const bool palm = glm::dot(player.palmOff, player.palmOff) > 0.5f;
        if (!hands.reach.Active() || (palm && hands.reach.touch != Touch::Push)) {
            ReachOn(hands.reach, *player.handAlong,
                    palm                           ? Touch::Push
                    : player.knobAlong.has_value() ? Touch::Knob
                                                   : Touch::Pinch);
        }
        if (player.knobAlong.has_value()) {
            hands.reach.knob = *player.knobAlong;
            hands.reach.knob.out = glm::normalize(
                glm::mix(player.knobAlongBefore.value_or(*player.knobAlong).out, hands.reach.knob.out, alpha));
        }
        hands.reach.swings += palm ? 0.0f : delta;
        if (player.knobLetsGoIn > 0.0f && player.knobLetsGoIn <= kKnobLeaves) {
            LeaveKnob(hands.reach, delta);
        } else {
            hands.reach.leaves = 0.0f;
        }
        hands.reach.place = glm::mix(player.handAlongBefore.value_or(*player.handAlong), *player.handAlong, alpha);
        hands.reach.flat = palm ? player.palmOff : hands.reach.flat;
        StepReach(hands.reach, delta, true);
    } else {
        // It stays until the thing is done, and goes with the drawer it opens.
        if (player.handOn.has_value()) {
            FollowHandle(world, player, hands.reach, delta);
        }
        if (player.reaching.has_value() && (player.handOn.has_value() || hands.reach.touch == Touch::Rummage)) {
            FindWayIn(world, player, hands.reach, eyes);
        }
        StepReach(hands.reach, delta, player.reaching.has_value());
        // Not at once: the door it has just opened takes it along on the next step.
        if (hands.reach.time > kHandReaches + 0.05f) {
            LeaveKnob(hands.reach, delta);
        }
    }
    // A shut door's knob is turned once her hand has closed on it, and comes back as the door goes.
    TurnKnob(hands.reach, delta,
             player.reaching.has_value() && player.reaching->turns && player.touchesIn <= kKnobTurns);
    hands.lastTouchesIn = player.reaching.has_value() ? touchesIn : 0.0f;
    // Both hands are busy with a reload: the thing is used, and no hand is seen to.
    const HandReach shown = player.reloading ? HandReach{} : hands.reach;
    for (WeaponHands& weapon : hands.weapons) {
        // The other weapon's hands wait out of sight, and stay there.
        const bool inHand = weapon.kind == player.weapon && !player.holstered;
        PoseReach(world, weapon, inHand ? shown : HandReach{}, eyes, look);
    }
    if (const scene::Climber* climber = game::OnLadder(world, playerEntity)) {
        PoseOnLadder(world, playerEntity, player, hands, climber->climb, look, delta);
        return;
    }
    OffLadder(world, hands);
    animation::Animator* bare = world.TryGet<animation::Animator>(hands.bare.model);
    auto* placed = world.TryGet<ecs::LocalTransform>(hands.bare.model);
    if (bare == nullptr || placed == nullptr) {
        return;
    }
    hands.both = hands.both && shown.Active() && shown.touch == Touch::Push;
    const bool both = hands.both && hands.bareRight.has_value();
    std::vector<animation::TurnedNode> right;
    if (both) {
        right = PoseRightArm(world, hands, shown, hands.palm, eyes, look);
    }
    PoseReach(world, hands.bare, shown, eyes, look, std::move(right));
    placed->scale = glm::vec3(player.holstered && shown.Active() ? 1.0f : 0.0f);
    // The other hand is not seen: down by her side.
    if (hands.bareRight.has_value()) {
        bare->SetLayerWeight(hands.rightFingers, both ? 1.0f : 0.0f, 0.1f);
    }
    if (hands.bareRight.has_value() && !both) {
        bare->SetIkTarget(*hands.bareRight, eyes + (look * glm::vec3(0.25f, -0.75f, 0.15f)),
                          eyes + (look * glm::vec3(0.45f, -0.5f, 0.4f)), 1.0f);
    }
    // From out of the view, not from the weapon that is not there: her shoulder where a shoulder is, coming up from
    // below.
    if (!bare->ModelPose().empty()) {
        const float weight = ReachWeight(shown.time);
        const std::span<const glm::mat4> clip = bare->AnimatedModelPose();
        const glm::vec3 shoulder((clip.empty() ? bare->ModelPose() : clip)[hands.bare.shoulder][3]);
        const glm::vec3 wanted = kShoulder - (math::kUp * (kArmRises * (1.0f - weight)));
        placed->translation = wanted - (placed->rotation * shoulder);
    }
}

glm::vec3 EyePosition(const scene::Scene& scene, const sandbox::Player& player) {
    return glm::mix(player.previousFeet, player.feet, scene.FixedAlpha()) + (math::kUp * player.eyeHeight);
}

/// What puts the eyes where a cutscene's camera is, as what a view adds to them.
void ViewFromCutscene(Eyes& eyes, const scene::Scene& scene, const sandbox::Player& player) {
    const std::optional<glm::vec3> position = scene.CinematicPosition();
    const std::optional<glm::vec3> target = scene.CinematicTarget();
    eyes.handoverLength = 0.0f;
    if (!position.has_value() || !target.has_value()) {
        return;
    }
    const glm::vec3 offset = *position - EyePosition(scene, player);
    const glm::vec3 toward = *target - *position;
    const float distance = glm::length(offset);
    if (distance > kHandoverReach || glm::length(toward) < 1e-4f) {
        return;
    }
    const glm::vec3 direction = glm::normalize(toward);
    eyes.handover = offset;
    eyes.handoverYaw = std::remainder(std::atan2(-direction.x, -direction.z) - player.yaw, glm::two_pi<float>());
    eyes.handoverPitch = std::asin(std::clamp(direction.y, -1.0f, 1.0f)) - player.pitch;
    eyes.handoverTime = 0.0f;
    // A second for three meters, and never a snap.
    eyes.handoverLength = std::clamp(distance * 0.4f, 0.6f, 1.8f);
}

/// The way back from a cutscene's picture, added to a view: all of it at first, none at the end.
void AddHandover(const Eyes& eyes, const sandbox::Player& player, sandbox::ViewMotion& view) {
    if (eyes.handoverLength <= 0.0f) {
        return;
    }
    const float left = 1.0f - Smooth(eyes.handoverTime / eyes.handoverLength);
    view.offset += glm::inverse(math::FromYawPitchRoll(player.yaw, 0.0f, 0.0f)) * (eyes.handover * left);
    view.yaw += eyes.handoverYaw * left;
    view.pitch += eyes.handoverPitch * left;
}

/// After the body moved, on a fixed step: what the frame is told of it, and the steps it takes.
void StepBody(scene::Scene& scene, ecs::Entity playerEntity, float step) {
    ecs::World& world = scene.World();
    sandbox::Player& player = world.Get<sandbox::Player>(playerEntity);
    Eyes& eyes = world.Get<Eyes>(playerEntity);
    const bool grounded = scene.Physics().IsOnGround(player.character);
    const glm::vec3 moved = player.walked;
    eyes.velocity = moved / std::max(step, 1e-4f);

    // The speed of the fall as it ended, which the game has set to nothing by now; and a jump as it starts.
    // Her shoulder against a door she runs into is felt as a landing is.
    if (std::exchange(player.struckDoor, false)) {
        eyes.landed = std::max(eyes.landed, kFeltDoor);
    }
    if (eyes.lastVertical < -kFeltLanding && player.verticalSpeed >= 0.0f) {
        eyes.landed = std::max(eyes.landed, -eyes.lastVertical);
    }
    if (eyes.lastVertical <= 0.01f && player.verticalSpeed > 1.5f) {
        eyes.jumped = true;
    }
    eyes.lastVertical = player.verticalSpeed;

    // A stair's step moves the feet at once: the eyes stay where they were, and catch up.
    const float speed = glm::length(glm::vec2(moved.x, moved.z)) / std::max(step, 1e-4f);
    player.previousEyeLag = player.eyeLag;
    if (grounded && eyes.grounded && !player.dead) {
        player.eyeLag -= moved.y;
    }
    player.eyeLag = std::clamp(StairLag(player.eyeLag, speed, step), -kStairMost, kStairMost);
    eyes.grounded = grounded;

    // The next steps, as long and as loud as the pace asks.
    player.stride = StrideAt(speed, player.crouching);
    player.stepVolume =
        player.crouching ? 0.45f : glm::mix(0.7f, 1.0f, Smooth((speed - kWalkSpeed) / (kRunSpeed - kWalkSpeed)));
}

void Update(scene::Scene& scene, ecs::Entity playerEntity, float delta) {
    ecs::World& world = scene.World();
    sandbox::Player& player = world.Get<sandbox::Player>(playerEntity);
    Eyes& eyes = world.Get<Eyes>(playerEntity);
    player.showCrosshair = false;
    player.aimPoint.reset();

    // A cutscene has the camera: the weapon is not in its picture, and the view will come back from where it ends.
    if (scene.InCinematic()) {
        eyes.inCutscene = true;
        eyes.aiming = false;
        ViewFromCutscene(eyes, scene, player);
        player.view = {};
        player.hold = {};
        AddHandover(eyes, player, player.view);
        sandbox::HideWeapons(scene, playerEntity);
        eyes.lastYaw = player.yaw;
        eyes.lastPitch = player.pitch;
        return;
    }
    eyes.inCutscene = false;

    const input::InputState& input = *eyes.input;
    const input::ActionMap& actions = *eyes.actions;
    const bool free = !player.dead && !player.held.IsValid() && !player.grab.has_value() && !player.climbing;
    const bool wantsFire = actions.IsDown(input, sandbox::Fire) || actions.Value(input, sandbox::FireTrigger) > 0.5f;
    eyes.aiming = free && (eyes.holdAim || actions.IsDown(input, Aim) || actions.Value(input, AimTrigger) > 0.5f);
    // The weapon put away (ADR-0188): aiming draws it first.
    if (player.holstered) {
        if (eyes.aiming) {
            sandbox::DrawWeapon(player);
        }
        eyes.aiming = false;
    }

    // The quick turn: half a turn, fast, not at once.
    if (free && actions.WasPressed(input, QuickTurn) && eyes.turning <= 0.0f) {
        eyes.turning = glm::pi<float>();
    }
    if (eyes.turning > 0.0f) {
        const float turned = std::min(eyes.turning, (glm::pi<float>() / kQuickTurnTime) * delta);
        player.yaw += turned;
        eyes.turning -= turned;
    }

    const glm::quat facing = math::FromYawPitchRoll(player.yaw, 0.0f, 0.0f);
    const glm::vec3 eye = EyePosition(scene, player);
    const float across = glm::dot(eyes.velocity, facing * math::kRight);
    const float ahead = glm::dot(eyes.velocity, facing * math::kForward);
    // The rules' run, however the button runs (ADR-0192).
    const bool running = player.running && eyes.grounded && ahead > kWalkSpeed * 1.4f;

    ViewInput told;
    told.velocity = {across, ahead};
    told.verticalSpeed = player.verticalSpeed;
    told.grounded = eyes.grounded;
    told.crouching = player.crouching;
    told.dead = player.dead;
    told.aiming = eyes.aiming && player.switching >= 0.3f;
    told.running = running;
    told.reloading = player.reloading;
    if (player.grab.has_value()) {
        told.grabbed = true;
        told.pushes = player.grab->struggle.thrown;
    }
    Hands* hands = world.TryGet<Hands>(playerEntity);
    told.hands = hands != nullptr && hands->On(player.weapon) && !player.holstered;
    told.longWeapon = player.weapon == sandbox::WeaponKind::Rifle;
    told.gait = glm::mix(player.previousGait, player.gait, static_cast<double>(scene.FixedAlpha()));
    told.turned = {std::remainder(player.yaw - eyes.lastYaw, glm::two_pi<float>()), player.pitch - eyes.lastPitch};
    told.health = std::clamp(static_cast<float>(player.health) / 80.0f, 0.0f, 1.0f);
    told.landed = std::exchange(eyes.landed, 0.0f);
    told.jumped = std::exchange(eyes.jumped, false);
    told.shot = player.sinceShot < eyes.lastSinceShot;
    if (player.hurtTime > eyes.lastHurtTime + 1e-3f) {
        // From the side it came from, or straight on.
        glm::vec3 from = player.hurtFrom - eye;
        from.y = 0.0f;
        told.hurt = player.hurtFromKnown && glm::length(from) > 1e-3f
                        ? glm::dot(glm::normalize(from), facing * math::kRight)
                        : 0.0f;
    }
    // What stands in front of the weapon: a wall or a door, not what it shoots at, nor what a shot would push.
    const glm::quat look = math::FromYawPitchRoll(player.yaw, player.pitch, 0.0f);
    const physics::PhysicsWorld& physics = scene.Physics();
    if (const std::optional<physics::RayHit> wall =
            physics.CastRay(eye, look * math::kForward, 1.5f, physics.CharacterBody(player.character));
        wall.has_value() && !physics.IsDynamic(wall->body) && !sandbox::IsZombie(scene, wall->body)) {
        told.clearance = wall->distance;
    }
    told.shake = scene.ShakeScale();
    eyes.lastYaw = player.yaw;
    eyes.lastPitch = player.pitch;
    eyes.lastSinceShot = player.sinceShot;
    eyes.lastHurtTime = player.hurtTime;

    eyes.output = StepView(eyes.state, told, delta);
    player.view = eyes.output.view;
    player.hold = eyes.output.hold;
    if (hands != nullptr) {
        for (WeaponHands& weapon : hands->weapons) {
            MoveHands(world, player, weapon, told.shot, eyes.output.hold.aim);
        }
        UpdateReach(world, playerEntity, player, *hands, eye + (facing * hands->leanWay * hands->lean), look, delta,
                    scene.FixedAlpha());
    }
    if (hands != nullptr) {
        // She leans to it, and back.
        const HandReach& reach = hands->reach;
        const glm::vec3 to = glm::mix(reach.from, reach.place, Smooth(reach.moving / ArrivesIn(reach))) - eye;
        // From what is as high as her eyes she keeps her head back, or her arm would fill her view.
        const float back = kKeepsBack * Smooth((to.y + 0.40f) / 0.25f);
        const bool leans = hands->reach.Active() && hands->reach.time <= kHandReaches + kHandStays;
        const float wanted =
            leans ? std::min(LeanFor(glm::length(to) - back, hands->reach.door, hands->reach.touch == Touch::Knob),
                             player.climbing ? kLeansOnLadder : 1.0f)
                  : 0.0f;
        hands->lean = glm::mix(wanted, hands->lean, std::exp(-kLeanRate * delta));
        if (hands->reach.Active()) {
            hands->leanWay = glm::inverse(facing) * glm::normalize(to + (look * math::kForward * 1e-3f));
        }
        player.view.offset += hands->leanWay * hands->lean;
        StowForBothHands(player, *hands, delta);
        // Into what she pushes with both hands she puts her weight, more as it gives.
        const float heaves =
            player.palms.has_value() && player.holstered
                ? 0.6f + (0.4f * game::HeavySpeed(player.pushing - game::kHeavyGivesAfter) / game::kHeavyFastest)
                : 0.0f;
        hands->heaves = glm::mix(heaves, hands->heaves, std::exp(-kHeavesRate * delta));
        player.view.offset += kPushLeans * hands->heaves;
        player.view.pitch -= kPushLooks * hands->heaves;
        // With a door in her hand she glances down at it.
        hands->glance = glm::mix(player.holdsDoor ? kGlance : 0.0f, hands->glance, std::exp(-kGlanceRate * delta));
        player.view.pitch -= hands->glance;
        // On a ladder her head tips a little with her body, from side to side.
        if (const scene::Climber* climber = game::OnLadder(world, playerEntity)) {
            const animation::ClimbPose& pose = climber->climb.Pose();
            player.view.roll +=
                std::asin(std::clamp((pose.turn * math::kRight).y, -1.0f, 1.0f)) * kHeadTips * pose.weight * told.shake;
        }
        // Her left hand crosses to what is on her right: the weapon goes down out of its way.
        const float crosses = Smooth((hands->leanWay.x + kStraight) / kCrosses);
        const float gives = player.reloading ? 0.0f : ReachWeight(hands->reach.time) * crosses;
        player.hold.offset += kGivesWay * gives;
        player.hold.turn += kGivesWayTurn * gives;
    }
    if (eyes.handoverLength > 0.0f) {
        AddHandover(eyes, player, player.view);
        eyes.handoverTime += delta;
        if (eyes.handoverTime >= eyes.handoverLength) {
            eyes.handoverLength = 0.0f;
        }
    }
    player.spreadScale = eyes.output.spread;
    // Aiming walks, and a shot stops a run: the weapon carried at a run comes up before it fires.
    player.speedScale = eyes.aiming ? kAimWalk : player.holdsDoor ? kHoldingWalk : 1.0f;
    // A door she holds is let go for the weapon.
    player.letsGo = player.letsGo || eyes.aiming || wantsFire;
    player.mayRun = !eyes.aiming && !wantsFire && !player.holdsDoor && player.sinceShot > 0.4f;
    // Nor does it fire pushed back by a wall, its muzzle up.
    player.mayFire = eyes.state.carried.value < 0.3f && eyes.state.wall.value < 0.6f;
    // The same turn of the hand turns the picture as far, drawn in or not.
    player.lookScale = 1.0f / eyes.output.zoom;
    if (scene::Camera* camera = world.TryGet<scene::Camera>(playerEntity)) {
        camera->zoom = eyes.output.zoom;
    }
}

/// The arms that she sees now, the left and the right: what her body's own follow.
std::array<ArmSource, 2> ArmsSeen(const ecs::World& world, ecs::Entity playerEntity) {
    const Hands* hands = world.TryGet<Hands>(playerEntity);
    const auto& player = world.Get<sandbox::Player>(playerEntity);
    if (hands == nullptr || player.dead) {
        return {};
    }
    if (!player.holstered) {
        for (const WeaponHands& weapon : hands->weapons) {
            if (weapon.kind == player.weapon) {
                const ArmSource arm{.model = weapon.model, .shown = true};
                return {arm, arm};
            }
        }
        return {};
    }
    const auto* bare = world.TryGet<ecs::LocalTransform>(hands->bare.model);
    const bool shown = bare != nullptr && bare->scale.x > 0.0f;
    return {ArmSource{.model = hands->bare.model, .shown = shown},
            ArmSource{.model = hands->bare.model, .shown = shown && (hands->both || player.climbing)}};
}

} // namespace

void Spring::Step(float target, float frequency, float damping, float delta) {
    // In steps short enough for the stiffest spring here, whatever the frame lasts.
    const int steps = std::clamp(static_cast<int>(std::ceil(delta * 240.0f)), 1, 48);
    const float step = delta / static_cast<float>(steps);
    const float pull = glm::two_pi<float>() * frequency;
    for (int index = 0; index < steps; ++index) {
        velocity += ((pull * pull * (target - value)) - (2.0f * damping * pull * velocity)) * step;
        value += velocity * step;
    }
}

sandbox::Movement FirstPersonMovement() {
    return {.walkSpeed = kWalkSpeed,
            .runFactor = kRunSpeed / kWalkSpeed,
            .acceleration = 11.0f,
            .braking = 14.0f,
            .airControl = 0.25f,
            .jumpSpeed = 3.1f,
            .gravity = 9.81f,
            .landingSpeed = 2.6f,
            .runsForward = true};
}

float StairLag(float lag, float speed, float step) {
    const float most = std::max({kStairLeast, kStairSlope * speed, kStairGain * std::abs(lag)}) * step;
    return lag > 0.0f ? std::max(lag - most, 0.0f) : std::min(lag + most, 0.0f);
}

float StrideAt(float speed, bool crouching) {
    const float stride = std::clamp(0.44f + (0.24f * speed), 0.5f, 1.6f);
    return crouching ? stride * 0.85f : stride;
}

Bob HeadBob(double gait, float speed, bool crouching, float limp) {
    const float run = Smooth((speed - kWalkSpeed) / (kRunSpeed - kWalkSpeed));
    // Under a walk's pace the head moves less, down to not at all.
    const float pace = std::clamp(speed / kWalkSpeed, 0.0f, 1.0f);
    float rise = glm::mix(kWalkRise, kRunRise, run) * pace;
    float sway = glm::mix(kWalkSway, kRunSway, run) * pace;
    float roll = glm::radians(glm::mix(kWalkRoll, kRunRoll, run)) * pace;
    const float nod = glm::radians(glm::mix(kWalkNod, kRunNod, run)) * pace;
    if (crouching) {
        rise *= 0.6f;
        sway *= 1.5f;
        roll *= 1.3f;
    }
    // Two steps, a left and a right, from 0 to 2.
    const auto phase = static_cast<float>(gait - (std::floor(gait * 0.5) * 2.0));
    const float pi = glm::pi<float>();
    // 1 as a foot lands, 0 between two; a run comes down harder and floats longer than a walk.
    const float strike = std::abs(std::cos(pi * phase));
    const float side = std::sin(pi * phase);
    Bob bob;
    bob.offset.y = rise * (1.0f - (2.0f * std::pow(strike, glm::mix(2.0f, 3.4f, run))));
    bob.offset.x = sway * side;
    bob.roll = -roll * side;
    // The nod comes a little after the foot.
    bob.pitch = -nod * std::cos(2.0f * pi * (phase - 0.12f));
    if (limp > 0.0f) {
        const float bad = std::pow(std::max(std::cos(pi * phase), 0.0f), 2.0f);
        bob.offset.y -= limp * 0.016f * pace * bad;
        bob.roll -= limp * glm::radians(0.9f) * pace * bad;
    }
    return bob;
}

ViewOutput StepView(ViewState& state, const ViewInput& input, float delta) {
    ViewOutput out;
    delta = std::clamp(delta, 0.0f, 0.1f);
    if (!state.started) {
        state.started = true;
        state.forward = input.velocity.y;
    }
    state.time += delta;
    const float shake = std::clamp(input.shake, 0.0f, 1.0f);
    state.speed = glm::mix(state.speed, glm::length(input.velocity), Towards(10.0f, delta));
    state.moving = glm::mix(state.moving, input.grounded && !input.dead ? 1.0f : 0.0f, Towards(8.0f, delta));
    const float run = Smooth((state.speed - kWalkSpeed) / (kRunSpeed - kWalkSpeed)) * state.moving;
    const float limp = std::clamp((0.35f - input.health) / 0.35f, 0.0f, 1.0f);

    // The steps. They wait in the air, where the gait waits.
    Bob bob = HeadBob(input.gait, state.speed, input.crouching, limp);
    bob.offset *= state.moving;
    bob.pitch *= state.moving;
    bob.roll *= state.moving;
    out.view.offset.x += bob.offset.x * shake;
    out.view.offset.y += bob.offset.y * shake;
    out.view.pitch += bob.pitch * shake;
    out.view.roll += bob.roll * shake;

    // A landing bends the knees, and a jump pushes off them.
    if (input.landed > kFeltLanding) {
        state.landing.velocity -= std::min(0.25f + (0.95f * (input.landed - kFeltLanding)), 6.0f);
    }
    if (input.jumped) {
        state.landing.velocity -= 0.35f;
    }
    state.landing.Step(0.0f, 2.4f, 0.6f, delta);
    const float dip = state.landing.value * glm::mix(0.5f, 1.0f, shake);
    out.view.offset.y += dip;
    out.view.pitch += dip * 0.3f;

    // Leaning: into a step to the side, forward into a run and as the pace picks up, back as it stops.
    state.strafe.Step(-input.velocity.x * glm::radians(0.42f), 3.0f, 0.9f, delta);
    out.view.roll += state.strafe.value * shake;
    state.forward = glm::mix(state.forward, input.velocity.y, Towards(6.0f, delta));
    const float gaining = input.velocity.y - state.forward;
    state.lean.Step((-0.012f * gaining) - (run * glm::radians(0.5f)), 3.5f, 1.0f, delta);
    out.view.pitch += state.lean.value * shake;
    out.view.offset.z -= run * 0.015f * shake;

    // Breath: slow at rest, short after a run or badly hurt.
    state.exertion = std::clamp(state.exertion + (input.running ? delta / 8.0f : -delta / 12.0f), 0.0f, 1.0f);
    const float winded = std::max(state.exertion, limp * 0.6f);
    state.breath = std::fmod(state.breath + (glm::two_pi<float>() * glm::mix(0.24f, 0.62f, winded) * delta),
                             glm::two_pi<float>() * 2.0f);
    out.view.offset.y += std::sin(state.breath) * glm::mix(0.0016f, 0.0058f, winded) * shake;
    out.view.pitch += std::sin(state.breath - 0.9f) * glm::radians(glm::mix(0.05f, 0.22f, winded)) * shake;

    // A blow knocks the head away from where it came from, and down.
    if (input.hurt.has_value()) {
        state.hurtRoll.velocity += std::clamp(*input.hurt, -1.0f, 1.0f) * 1.9f;
        state.hurtPitch.velocity -= 1.3f;
        if (*input.hurt != 0.0f) {
            state.fallSide = *input.hurt > 0.0f ? 1.0f : -1.0f;
        }
    }
    state.hurtRoll.Step(0.0f, 3.0f, 0.45f, delta);
    state.hurtPitch.Step(0.0f, 3.0f, 0.5f, delta);
    const float blow = glm::mix(0.4f, 1.0f, shake);
    out.view.roll += state.hurtRoll.value * blow;
    out.view.pitch += state.hurtPitch.value * blow;

    // Held (ADR-0222): pulled in to it, thrown to the side it throws her to, shaken all the while, and the weapon down.
    state.grabbed.Step(input.grabbed ? 1.0f : 0.0f, 2.6f, 0.75f, delta);
    state.pushed.Step(input.grabbed ? static_cast<float>(input.pushes) : 0.0f, 3.2f, 0.5f, delta);
    const float grabbed = std::clamp(state.grabbed.value, 0.0f, 1.0f);
    const float tremble = std::sin(state.time * 31.0f) + (0.6f * std::sin((state.time * 47.0f) + 1.3f));
    out.view.offset.z -= 0.05f * grabbed;
    out.view.offset.x += 0.05f * state.pushed.value * shake;
    out.view.offset.y -= 0.04f * grabbed;
    out.view.roll -= glm::radians(5.0f) * state.pushed.value * shake;
    out.view.yaw -= glm::radians(3.5f) * state.pushed.value * shake;
    out.view.pitch += glm::radians(0.35f) * tremble * grabbed * shake;

    // Dying, the head goes over to the side the last blow sent it.
    state.fallen.Step(input.dead ? 1.0f : 0.0f, 1.4f, 0.8f, delta);
    out.view.roll += state.fallSide * glm::radians(42.0f) * state.fallen.value;
    out.view.pitch -= glm::radians(8.0f) * state.fallen.value;

    // The weapon. A wall in front of it pushes it back and up, and takes it off the eye.
    state.wall.Step(Smooth((kWallReach - input.clearance) / kWallDepth), 4.0f, 1.0f, delta);
    const float wall = std::clamp(state.wall.value, 0.0f, 1.0f);
    state.aim.Step(input.aiming && !input.reloading ? 1.0f - wall : 0.0f, 3.4f, 0.82f, delta);
    const float aim = std::clamp(state.aim.value, 0.0f, 1.0f);
    out.hold.aim = aim;
    state.carried.Step(input.running && !input.aiming && !input.reloading ? 1.0f : 0.0f, 2.8f, 0.9f, delta);
    const float carried = std::clamp(state.carried.value, 0.0f, 1.0f);
    state.crouched.Step(input.crouching ? 1.0f : 0.0f, 2.5f, 0.9f, delta);
    state.reload.Step(input.reloading ? 1.0f : 0.0f, 3.0f, 0.9f, delta);
    const float low = std::clamp(state.crouched.value, 0.0f, 1.0f) * (1.0f - aim);
    // At the hip it moves freely; on the eye it is held.
    const float loose = 1.0f - (0.82f * aim);

    // It trails a turn of the view, and catches up.
    const glm::vec2 turning = delta > 1e-5f ? input.turned / delta : glm::vec2(0.0f);
    state.swayYaw.Step(std::clamp(-turning.x * 0.022f, -glm::radians(3.2f), glm::radians(3.2f)) * loose, 5.0f, 0.6f,
                       delta);
    state.swayPitch.Step(std::clamp(-turning.y * 0.022f, -glm::radians(2.4f), glm::radians(2.4f)) * loose, 5.0f, 0.6f,
                         delta);
    out.hold.turn.y += state.swayYaw.value;
    out.hold.turn.x += state.swayPitch.value;
    out.hold.offset.x -= state.swayYaw.value * 0.35f;
    out.hold.offset.y += state.swayPitch.value * 0.3f;

    // It swings with the steps, more than the head and behind it, and most carried at a run.
    const float swing = loose * (1.0f + (1.2f * carried));
    out.hold.offset.x += bob.offset.x * 0.7f * swing;
    out.hold.offset.y -= bob.offset.y * 0.45f * swing;
    out.hold.turn.z -= bob.roll * 1.5f * swing;

    // It floats up in a fall, and comes down hard with the landing.
    if (input.landed > kFeltLanding) {
        state.lift.velocity -= std::min(input.landed * 0.11f, 0.9f);
    }
    if (input.jumped) {
        state.lift.velocity -= 0.25f;
    }
    state.lift.Step(input.grounded ? 0.0f : std::clamp(-input.verticalSpeed * 0.006f, -0.02f, 0.03f), 3.0f, 0.55f,
                    delta);
    const float lifted = state.lift.value * (1.0f - (0.6f * aim));
    out.hold.offset.y += lifted;
    out.hold.turn.x += lifted * 1.2f;

    // At the hip it points a little inwards, at what the eyes look at a few steps away.
    out.hold.turn.y += glm::radians(2.2f) * (1.0f - aim);
    out.hold.turn.x += glm::radians(0.8f) * (1.0f - aim);
    // Carried at a run: low, across the body, its muzzle down. Crouched: closer, and canted.
    out.hold.offset += glm::vec3(-0.045f, -0.055f, 0.03f) * carried;
    out.hold.turn += glm::vec3(glm::radians(-16.0f), glm::radians(24.0f), glm::radians(10.0f)) * carried;
    out.hold.offset += glm::vec3(-0.012f, 0.012f, 0.015f) * low;
    out.hold.turn.z += glm::radians(7.0f) * low;
    out.hold.offset += glm::vec3(-0.02f, -0.07f, 0.15f) * wall;
    out.hold.turn.x += glm::radians(58.0f) * wall;
    // A reload is done where it is seen: the weapon comes up in front of the eyes, its muzzle up and its grip
    // turned in, against the game's own reload, which takes it down out of sight.
    const float reload = std::clamp(state.reload.value, 0.0f, 1.0f);
    if (input.hands) {
        // With hands on it (ADR-0178) the reload is theirs: their clip brings the weapon up to where the hand that
        // brings the magazine is seen to put it in, and neither the view nor the game moves it.
        out.hold.reloads = true;
        out.hold.offset += (input.longWeapon ? kRifleHandsOffset : kHandsOffset) * (1.0f - aim);
    } else {
        out.hold.offset += glm::vec3(-0.035f, 0.1f, 0.02f) * reload;
        out.hold.turn += glm::vec3(glm::radians(34.0f), glm::radians(8.0f), glm::radians(-14.0f)) * reload;
    }

    out.hold.offset += glm::vec3(-0.03f, -0.16f, 0.06f) * grabbed;
    out.hold.turn.x += glm::radians(-22.0f) * grabbed;

    // A shot twists it in the hand, never twice the same; a blow shakes it.
    state.sinceShot += delta;
    if (input.shot) {
        state.sinceShot = 0.0f;
        state.kickYaw.velocity += Dice(state.seed) * 1.4f;
        state.kickRoll.velocity += Dice(state.seed) * 2.2f;
        state.focus *= 0.45f;
    }
    state.kickYaw.Step(0.0f, 6.0f, 0.5f, delta);
    state.kickRoll.Step(0.0f, 6.0f, 0.5f, delta);
    out.hold.turn.y += state.kickYaw.value * (1.0f - (0.5f * aim));
    out.hold.turn.z += state.kickRoll.value + (state.hurtRoll.value * 1.5f);
    out.hold.offset.y += state.hurtPitch.value * 0.05f;

    // It breathes with the body; on the eye, the breath is what moves the sights.
    out.hold.offset.y += std::sin(state.breath - 0.5f) * glm::mix(0.0012f, 0.004f, winded) * (1.0f - (0.5f * aim));
    out.hold.turn.x += std::sin(state.breath + 1.3f) * glm::radians(glm::mix(0.05f, 0.35f, winded)) * aim;
    out.hold.turn.y += std::sin((state.breath * 0.5f) + 0.4f) * glm::radians(glm::mix(0.04f, 0.28f, winded)) * aim;

    // Held still on the eye, the hand steadies; a step or a turn of the view unsettles it.
    const bool still = state.speed < 0.35f && glm::length(turning) < 0.9f && input.grounded;
    if (input.aiming && aim > 0.6f) {
        state.focus = std::clamp(state.focus + (still ? delta / kSteadyTime : -2.5f * delta), 0.0f, 1.0f);
    } else {
        state.focus = std::max(state.focus - (4.0f * delta), 0.0f);
    }
    const float hip = 1.5f + (1.2f * Smooth(state.speed / kRunSpeed)) + (input.grounded ? 0.0f : 1.5f);
    const float raised = glm::mix(0.85f, 0.22f, state.focus) + (0.6f * Smooth(state.speed / kWalkSpeed));
    out.spread = glm::mix(hip, raised, aim);
    out.reticle = std::clamp((out.spread - 0.2f) / 3.0f, 0.0f, 1.0f);
    out.zoom = 1.0f + (kAimZoom * Smooth(aim));
    return out;
}

core::Result<void> AddFirstPerson(scene::Scene& scene, const FirstPersonSetup& setup) {
    ecs::World& world = scene.World();
    ecs::Entity playerEntity;
    world.Each<sandbox::Player>([&playerEntity](ecs::Entity entity, const sandbox::Player&) { playerEntity = entity; });
    if (playerEntity.IsNull()) {
        return core::MakeError(core::ErrorCode::InvalidState, "manor", "No player to see through the eyes of");
    }
    if (setup.input == nullptr || setup.actions == nullptr) {
        return core::MakeError(core::ErrorCode::InvalidArgument, "manor", "The first person needs input and actions");
    }
    sandbox::Player& player = world.Get<sandbox::Player>(playerEntity);
    player.movement = FirstPersonMovement();
    player.eyeSpring = kStanceSpring;
    player.showCrosshair = false;
    // The shot's flash is half a meter in front of the eyes here: in the fog it would be a white haze over the
    // sights, long after the shot.
    if (scene::Light* flash = world.TryGet<scene::Light>(player.muzzleFlash)) {
        flash->flash = true;
    }
    Eyes eyes;
    eyes.input = setup.input;
    eyes.actions = setup.actions;
    eyes.holdAim = setup.holdAim;
    eyes.lastYaw = player.yaw;
    eyes.lastPitch = player.pitch;
    eyes.lastHurtTime = player.hurtTime;
    world.Add<Eyes>(playerEntity, eyes);
    // The weapons held by hands. Without its model a weapon stays as it was, alone.
    Hands hands;
    for (const auto& [kind, path] : {std::pair(sandbox::WeaponKind::Handgun, std::cref(setup.hands)),
                                     std::pair(sandbox::WeaponKind::Rifle, std::cref(setup.rifleHands))}) {
        if (path.get().empty()) {
            continue;
        }
        const ecs::Entity model = sandbox::HoldWeaponAs(scene, playerEntity, kind, path);
        if (animation::Animator* animator = world.TryGet<animation::Animator>(model)) {
            WeaponHands weapon{.kind = kind, .model = model, .finger = animator->AddLayer({.roots = {"index_01_r"}})};
            animator->Play("finger_trigger", {.fade = 0.0f}, weapon.finger);
            animator->SetLayerWeight(weapon.finger, 0.0f, 0.0f);
            SetUpReach(*animator, weapon);
            hands.weapons.push_back(weapon);
        }
    }
    if (!setup.hands.empty()) {
        hands.bare = {.model = sandbox::AddBareArms(scene, playerEntity, sandbox::WeaponKind::Handgun, setup.hands)};
        if (animation::Animator* animator = world.TryGet<animation::Animator>(hands.bare.model)) {
            animator->Play("reload", {.loop = false, .speed = 0.0f, .fade = 0.0f});
            SetUpReach(*animator, hands.bare);
            hands.bareTurn = world.Get<ecs::LocalTransform>(hands.bare.model).rotation;
            hands.bareRight = animator->AddTwoBoneIk("upperarm_r", "lowerarm_r", "hand_r");
            hands.rightFingers =
                animator->AddLayer({.roots = {"thumb_01_r", "index_01_r", "middle_01_r", "ring_01_r", "pinky_01_r"}});
            animator->Play("reach_flat_r", {.loop = false, .fade = 0.0f}, hands.rightFingers);
            animator->SetLayerWeight(hands.rightFingers, 0.0f, 0.0f);
            const std::vector<std::string>& names = animator->Clips().names;
            hands.rightHand = NodeNamed(names, "hand_r");
            hands.rightShoulder = NodeNamed(names, "upperarm_r");
            if (std::max(hands.rightHand, hands.rightShoulder) >= names.size()) {
                hands.bareRight.reset();
            }
            world.Get<sandbox::Player>(playerEntity).handReaches = kHandReaches;
            world.Get<sandbox::Player>(playerEntity).knobTurns = kKnobCloses + kKnobTurns;
            world.Get<sandbox::Player>(playerEntity).pushesDoors = true;
        }
    }
    if (!setup.body.empty()) {
        std::vector<ecs::Entity> held{hands.bare.model};
        for (const WeaponHands& weapon : hands.weapons) {
            held.push_back(weapon.model);
        }
        // Without it she is as she was: unseen.
        if (const core::Result<void> body = AddFirstPersonBody(scene, playerEntity, setup.body, held); !body) {
            DAI_LOG_WARNING("manor", "No body for the first person: {}", core::Format(body.error()));
        }
    }
    if (!hands.weapons.empty()) {
        world.Add<Hands>(playerEntity, std::move(hands));
    }

    // After the game's own: its movement on the fixed steps, its look and its weapons on the frames.
    scene.FixedSystems().Add("First person body", [&scene, playerEntity](ecs::World& world, core::Seconds step) {
        if (world.IsAlive(playerEntity) && world.Has<Eyes>(playerEntity) && !scene.InCinematic()) {
            StepBody(scene, playerEntity, static_cast<float>(step.count()));
        }
    });
    scene.FrameSystems().Add("First person", [&scene, playerEntity](ecs::World& world, core::Seconds delta) {
        if (world.IsAlive(playerEntity) && world.Has<Eyes>(playerEntity)) {
            Update(scene, playerEntity, static_cast<float>(delta.count()));
            UpdateFirstPersonBody(scene, playerEntity, ArmsSeen(world, playerEntity),
                                  static_cast<float>(delta.count()));
        }
    });
    return {};
}

void DrawFirstPersonReticle(ui::Canvas& canvas, scene::Scene& scene, bool ticks) {
    const Eyes* eyes = nullptr;
    const sandbox::Player* player = nullptr;
    scene.World().Each<Eyes, sandbox::Player>(
        [&](ecs::Entity /*entity*/, const Eyes& found, const sandbox::Player& body) {
            eyes = &found;
            player = &body;
        });
    // Nothing to aim with a weapon put away (ADR-0188).
    if (eyes == nullptr || player->dead || player->holstered || scene.InCinematic()) {
        return;
    }
    // Gone as the sights come up: they are the reticle then.
    const float shown = (1.0f - Smooth(eyes->output.hold.aim * 1.6f)) *
                        (1.0f - std::clamp(eyes->state.carried.value * 1.5f, 0.0f, 1.0f));
    if (shown <= 0.01f) {
        return;
    }
    const glm::vec2 center = canvas.Size() * 0.5f;
    // A white dot with a faint dark edge, which shows it on a white wall (ADR-0232).
    canvas.FillRect({center - glm::vec2(2.5f), glm::vec2(5.0f)}, {0.0f, 0.0f, 0.0f, 0.25f * shown});
    canvas.FillRect({center - glm::vec2(1.5f), glm::vec2(3.0f)}, {1.0f, 1.0f, 1.0f, 0.8f * shown});
    // With something in the hands there is nothing to aim.
    if (!ticks || player->held.IsValid()) {
        return;
    }
    const float gap = 7.0f + (30.0f * eyes->output.reticle);
    const glm::vec4 tick{1.0f, 1.0f, 1.0f, 0.55f * shown};
    for (const glm::vec2 direction :
         {glm::vec2(1.0f, 0.0f), glm::vec2(-1.0f, 0.0f), glm::vec2(0.0f, 1.0f), glm::vec2(0.0f, -1.0f)}) {
        const glm::vec2 size = direction.x != 0.0f ? glm::vec2(8.0f, 2.0f) : glm::vec2(2.0f, 8.0f);
        canvas.FillRect({center + (direction * (gap + 4.0f)) - (size * 0.5f), size}, tick);
    }
}

} // namespace manor
