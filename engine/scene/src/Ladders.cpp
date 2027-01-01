// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Ladders.hpp>
#include <daidalos/scene/Movers.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cmath>
#include <limits>

namespace daidalos::scene {

namespace {

constexpr float kReach = 0.9f;       // Meters from where one gets on, across the floor.
constexpr float kReachHeight = 0.5f; // And up or down.
constexpr float kFaces = 0.5f;       // The cosine between where one looks and the ladder, from its foot.
constexpr float kShoulders = 0.2f;   // Half as wide as what must be clear over a body.
constexpr float kOverHead = 0.35f;   // Clear over the shoulders: the head, and a step up.

} // namespace

animation::LadderLine LadderInWorld(const Ladder& ladder, const glm::mat4& entityToWorld) {
    // Leaning, its top is further from who climbs than its foot.
    const glm::vec3 along(0.0f, std::cos(ladder.lean), -std::sin(ladder.lean));
    const glm::vec3 up = glm::vec3(entityToWorld * glm::vec4(along, 0.0f));
    const glm::vec3 side = glm::vec3(entityToWorld * glm::vec4(math::kRight, 0.0f));
    const float scale = glm::length(up);
    animation::LadderLine line;
    line.foot = glm::vec3(entityToWorld * glm::vec4(ladder.foot, 1.0f));
    line.along = glm::normalize(up);
    line.toward = glm::normalize(glm::cross(side, up));
    line.width = ladder.width * glm::length(side);
    line.first = ladder.first * scale;
    line.spacing = ladder.spacing * scale;
    line.rungs = ladder.rungs;
    line.rails = RailsOf(ladder) * scale;
    line.treads = ladder.treads;
    if (ladder.floor.has_value()) {
        line.floor = entityToWorld[3].y + (*ladder.floor * glm::length(glm::vec3(entityToWorld[1])));
        line.landing = ladder.landing;
    }
    return line;
}

bool RoomToStand(const physics::PhysicsWorld& physics, const glm::vec3& feet, float height, physics::BodyId ignore) {
    const glm::vec3 knee = feet + (math::kUp * 0.4f);
    if (!physics.CastRay(knee, -math::kUp, 0.6f, ignore)) {
        return false;
    }
    for (const glm::vec3& side :
         {glm::vec3(0.0f), glm::vec3(kShoulders, 0.0f, 0.0f), glm::vec3(-kShoulders, 0.0f, 0.0f),
          glm::vec3(0.0f, 0.0f, kShoulders), glm::vec3(0.0f, 0.0f, -kShoulders)}) {
        if (physics.CastRay(knee + side, math::kUp, height - 0.4f, ignore)) {
            return false;
        }
    }
    return true;
}

std::optional<LadderEnd> LadderInReach(ecs::World& world, const animation::Standing& standing) {
    std::optional<LadderEnd> found;
    float nearest = kReach;
    world.Each<Ladder>([&](ecs::Entity entity, const Ladder& ladder) {
        const animation::LadderLine line = LadderInWorld(ladder, math::ToMatrix(WorldPose(world, entity)));
        // A grown body's own lengths: where it gets on differs little from one to another.
        const animation::Climb climb(line, {}, animation::Climb::End::Bottom, standing);
        for (const auto end : {animation::Climb::End::Bottom, animation::Climb::End::Top}) {
            if (end == animation::Climb::End::Top && !line.floor.has_value()) {
                continue;
            }
            const animation::Standing at = climb.StandingAt(end);
            const glm::vec3 off = at.feet - standing.feet;
            const float across = glm::length(glm::vec3(off.x, 0.0f, off.z));
            if (across > nearest || std::abs(off.y) > kReachHeight ||
                (end == animation::Climb::End::Bottom && glm::dot(at.facing, standing.facing) < kFaces)) {
                continue;
            }
            nearest = across;
            found = LadderEnd{entity, end};
        }
    });
    return found;
}

bool StartClimbing(ecs::World& world, ecs::Entity entity, ecs::Entity model, const LadderEnd& at,
                   const animation::Standing& standing, physics::CharacterHandle character) {
    const Ladder* ladder = world.TryGet<Ladder>(at.ladder);
    const auto* animator = model.IsNull() ? nullptr : world.TryGet<animation::Animator>(model);
    if (ladder == nullptr || (!model.IsNull() && (animator == nullptr || animator->Climber() == nullptr))) {
        return false;
    }
    if (world.Has<Climber>(entity)) {
        world.Remove<Climber>(entity);
    }
    world.Add<Climber>(
        entity, Climber{.ladder = at.ladder,
                        .climb = animation::Climb(LadderInWorld(*ladder, math::ToMatrix(WorldPose(world, at.ladder))),
                                                  animator != nullptr ? animator->Climber()->Measures()
                                                                      : animation::ClimberRig::Lengths{},
                                                  at.end, standing),
                        .model = model,
                        .character = character});
    return true;
}

void UpdateClimbers(ecs::World& world, physics::PhysicsWorld& physics, float delta) {
    world.Each<Climber>([&world, &physics, delta](ecs::Entity entity, Climber& climber) {
        animation::Climb& climb = climber.climb;
        auto* animator = climber.model.IsNull() ? nullptr : world.TryGet<animation::Animator>(climber.model);
        const bool lost = !climber.model.IsNull() && (animator == nullptr || animator->Climber() == nullptr);
        if (lost || climb.Where() == animation::Climb::Phase::Done) {
            return;
        }
        // Something over it: a shut hatch, a body on the ladder above, no room to stand at the top.
        const animation::ClimberRig::Lengths& body = climb.Body();
        const physics::BodyId own = climber.character ? physics.CharacterBody(climber.character) : physics::BodyId{};
        const animation::ClimbPose& now = climb.Pose();
        const glm::vec3 side = now.turn * math::kRight * kShoulders;
        const float up = body.shoulders + kOverHead + climb.Ladder().spacing;
        bool blocked = false;
        for (const glm::vec3& from : {now.pelvis, now.pelvis + side, now.pelvis - side}) {
            blocked = blocked || physics.CastRay(from, now.turn * math::kUp, up, own).has_value();
        }
        if (climb.Ladder().floor.has_value() && climb.Rung() >= climb.HighestRung()) {
            blocked = blocked || !RoomToStand(physics, climb.StandingAt(animation::Climb::End::Top).feet,
                                              body.hips + body.shoulders + 0.3f, own);
        }
        climb.Advance(delta, climber.wanted, blocked);
        if (animator != nullptr) {
            animator->SetClimb(climb.Pose());
        }

        const animation::Standing place = climb.Place();
        if (climber.character) {
            physics.SetCharacterPosition(climber.character, place.feet);
        }
        if (auto* local = climber.places ? world.TryGet<ecs::LocalTransform>(entity) : nullptr) {
            const ecs::Entity parent = world.Parent(entity);
            const math::Transform above = parent.IsNull() ? math::Transform{} : WorldPose(world, parent);
            const glm::quat turn = glm::angleAxis(std::atan2(-place.facing.x, -place.facing.z), math::kUp);
            local->translation = glm::vec3(glm::inverse(math::ToMatrix(above)) * glm::vec4(place.feet, 1.0f));
            local->rotation = glm::normalize(glm::inverse(above.rotation) * turn);
        }
    });
}

} // namespace daidalos::scene
