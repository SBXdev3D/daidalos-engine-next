// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>

#include <game/world/Ladders.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace game {

using namespace daidalos;
using animation::Climb;

namespace {

// Radians off the ladder they look: at rest over a shoulder, climbing, and while they get on or off.
constexpr float kLooksAtRest = glm::radians(150.0f);
constexpr float kLooksClimbing = glm::radians(70.0f);
constexpr float kLooksGettingOn = glm::radians(35.0f);
constexpr float kLooksBack = 8.0f; // How fast a look further than that comes back, as a rate.
constexpr float kPushesOff = 1.1f; // Meters a second away from the ladder they let go of.
// The eyes: back from the rungs, as far as a neck goes, so that both hands are seen; and with a look over the shoulder
// to its side and back.
constexpr float kEyesAhead = -0.08f;
constexpr float kLeansAside = 0.12f;
constexpr float kLeansBack = 0.10f;
constexpr float kBends = 0.7f;   // Of the back's lean, where the eyes are.
constexpr float kSettles = 5.0f; // How fast a view softened by the settings follows, as a rate.
constexpr float kWish = 0.3f;    // A stick moved less than this asks for nothing.

float YawOf(const glm::vec3& facing) {
    return std::atan2(-facing.x, -facing.z);
}

float Between(float from, float to) {
    return std::remainder(to - from, glm::two_pi<float>());
}

/// Off the ladder, as the climb left them or falling.
void GetOff(ecs::World& world, ecs::Entity entity, Carrier& carrier) {
    const ecs::Entity model = world.Get<scene::Climber>(entity).model;
    world.Remove<scene::Climber>(entity);
    if (auto* animator = model.IsNull() ? nullptr : world.TryGet<animation::Animator>(model)) {
        animator->SetClimb({});
    }
    carrier.climbing = false;
    carrier.climbEyes = glm::vec3(0.0f);
}

} // namespace

const scene::Climber* OnLadder(const ecs::World& world, ecs::Entity entity) {
    return world.TryGet<scene::Climber>(entity);
}

bool GetOnLadder(ecs::World& world, ecs::Entity entity, Carrier& carrier) {
    const animation::Standing stands{carrier.feet, math::FromYawPitchRoll(carrier.yaw, 0.0f, 0.0f) * math::kForward};
    const std::optional<scene::LadderEnd> end = scene::LadderInReach(world, stands);
    if (carrier.climbing || !end.has_value() ||
        !scene::StartClimbing(world, entity, carrier.body, *end, stands, carrier.character)) {
        return false;
    }
    world.Get<scene::Climber>(entity).places = false;
    carrier.climbing = true;
    carrier.climbFacing = carrier.yaw;
    carrier.knockedOff = false;
    carrier.climbEyes = glm::vec3(0.0f);
    carrier.climbSettles.reset();
    return true;
}

void UpdateLadders(ecs::World& world, ecs::Entity entity, Carrier& carrier, const ClimbWish& wish, float eyeHeight,
                   float shake, float delta) {
    auto* climber = world.TryGet<scene::Climber>(entity);
    const bool knocked = std::exchange(carrier.knockedOff, false);
    if (climber == nullptr) {
        carrier.climbing = false;
        return;
    }
    Climb& climb = climber->climb;
    const Climb::Phase phase = climb.Where();
    carrier.feet = climb.Place().feet;
    if (phase == Climb::Phase::Done) {
        GetOff(world, entity, carrier);
        return;
    }
    const bool holds = phase == Climb::Phase::Climbing || phase == Climb::Phase::Sliding;
    if (carrier.dead || knocked || (wish.letsGo && holds) || !world.IsAlive(climber->ladder)) {
        glm::vec3 away = climb.Ladder().toward;
        away.y = 0.0f;
        carrier.thrownOff = glm::normalize(away) * kPushesOff;
        GetOff(world, entity, carrier);
        return;
    }
    const bool asks = std::abs(wish.along) > kWish;
    if (asks && wish.along < 0.0f && wish.hurries && climb.Slide()) {
        DAI_LOG_INFO("game", "Slides down the ladder");
    }
    climber->wanted = asks ? wish.along * (wish.hurries ? kClimbFast : kClimbSpeed) : 0.0f;

    // The eyes, from where one who stands at those feet has them.
    const float angle = Between(YawOf(climb.Place().facing), carrier.yaw);
    const glm::vec3 eyes = EyesOnLadder(climb, eyeHeight, angle);
    if (!carrier.climbSettles.has_value()) {
        carrier.climbSettles = eyes;
    }
    // The climb's own rise, a step at a time, as much of it as the player wants.
    carrier.climbSettles = glm::mix(eyes, *carrier.climbSettles, std::exp(-kSettles * delta));
    const glm::vec3 seen = glm::mix(*carrier.climbSettles, eyes, std::max(shake, 0.15f));
    carrier.climbEyes = seen - carrier.feet - (math::kUp * eyeHeight);
}

void TurnOnLadder(const Climb& climb, Carrier& carrier, float delta) {
    const float facing = YawOf(climb.Place().facing);
    carrier.yaw += Between(carrier.climbFacing, facing);
    carrier.climbFacing = facing;
    const float most = climb.Resting()                           ? kLooksAtRest
                       : climb.Where() == Climb::Phase::Climbing ? kLooksClimbing
                                                                 : kLooksGettingOn;
    const float off = Between(facing, carrier.yaw);
    carrier.yaw += (std::clamp(off, -most, most) - off) * (1.0f - std::exp(-kLooksBack * delta));
}

float OverShoulder(float angle) {
    const float share = std::clamp((std::abs(angle) - kLooksClimbing) / (kLooksAtRest - kLooksClimbing), 0.0f, 1.0f);
    return share * share * (3.0f - (2.0f * share));
}

namespace {

/// Where the eyes of a body in this pose are; on is whether it still has the ladder.
glm::vec3 EyesIn(const animation::ClimbPose& pose, float hips, bool on, float eyeHeight, float angle) {
    const glm::quat back = pose.turn * glm::angleAxis(-pose.lean * kBends, math::kRight);
    const float over = OverShoulder(angle);
    // Yaw grows to the left.
    const float side = angle > 0.0f ? -1.0f : 1.0f;
    return pose.pelvis + (back * math::kUp * (eyeHeight - hips)) +
           (back * math::kForward * (on ? kEyesAhead * pose.weight : 0.0f)) +
           (pose.turn * (math::kRight * (side * kLeansAside * over) - (math::kForward * (kLeansBack * over))));
}

} // namespace

glm::vec3 EyesOnLadder(const Climb& climb, float eyeHeight, float angle) {
    return EyesIn(climb.Pose(), climb.Body().hips, climb.Where() != Climb::Phase::Done, eyeHeight, angle);
}

std::optional<LadderView> LowestView(const Climb& climb, float eyeHeight, const glm::vec3& place,
                                     const std::function<bool(const glm::vec3& eyes)>& satisfies) {
    const float facing = YawOf(-climb.Ladder().toward);
    for (std::uint32_t rung = 0; rung <= climb.HighestRung(); ++rung) {
        const animation::ClimbPose pose = climb.RestAt(rung);
        const float angle = Between(facing, YawOf(place - EyesIn(pose, climb.Body().hips, true, eyeHeight, 0.0f)));
        const glm::vec3 eyes = EyesIn(pose, climb.Body().hips, true, eyeHeight, angle);
        if (std::abs(angle) <= kLooksAtRest && satisfies(eyes)) {
            return LadderView{rung, eyes};
        }
    }
    return std::nullopt;
}

LadderPlace PlaceOnLadder(const Climb& climb) {
    const bool top = climb.Ladder().floor.has_value() && climb.Rung() * 2 > climb.HighestRung();
    return {climb.StandingAt(top ? Climb::End::Top : Climb::End::Bottom), climb.Rung()};
}

bool BackOnLadder(ecs::World& world, ecs::Entity entity, Carrier& carrier, std::uint32_t rung) {
    constexpr float kStep = 1.0f / 60.0f;
    constexpr float kLongest = 60.0f;
    const float yaw = carrier.yaw;
    if (!GetOnLadder(world, entity, carrier)) {
        return false;
    }
    Climb& climb = world.Get<scene::Climber>(entity).climb;
    // At once: there they were. The last step to it is let finish by itself.
    for (float time = 0.0f; time < kLongest && !(climb.Resting() && climb.Rung() == rung); time += kStep) {
        const auto left = static_cast<int>(std::min(rung, climb.HighestRung())) - static_cast<int>(climb.Rung());
        const bool goes = climb.Resting() ? left != 0 : left > 1 || left < 0;
        climb.Advance(kStep, !goes ? 0.0f : left > 0 ? 1.0f : -1.0f);
    }
    static_cast<void>(climb.TakeContacts());
    carrier.feet = climb.Place().feet;
    carrier.climbFacing = YawOf(climb.Place().facing);
    carrier.yaw = yaw;
    return true;
}

} // namespace game
