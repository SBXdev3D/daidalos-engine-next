// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/CreakingFloors.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/vector_relational.hpp>

#include <algorithm>

using namespace daidalos;

namespace game {

namespace {

// Under this share of a walk's speed, a floor holds: a stick barely pushed. Crouching always goes softly.
constexpr float kSoftly = 0.75f;
// The feet leave boards this far past them, in meters, so that standing at their edge does not creak again and again.
constexpr float kLeave = 0.15f;
// A creak at a walk and at a run (ADR-0190): over a step (0.7), then nearly a door (2.0). And how far each is heard,
// where a step is heard at 6 m and a shot at 30.
constexpr Creak kWalking{.volume = 1.0f, .reach = 10.0f};
constexpr Creak kRunning{.volume = 1.8f, .reach = 16.0f};

} // namespace

CreakingFloor MakeCreakingFloor(const glm::mat4& box) {
    return {.toBox = glm::inverse(box),
            .size = {glm::length(glm::vec3(box[0])), glm::length(glm::vec3(box[1])), glm::length(glm::vec3(box[2]))}};
}

bool IsOn(const CreakingFloor& floor, const glm::vec3& feet, float margin) {
    const glm::vec3 inside = glm::abs(glm::vec3(floor.toBox * glm::vec4(feet, 1.0f)));
    return glm::all(glm::lessThanEqual(inside, glm::vec3(0.5f) + (glm::vec3(margin) / floor.size)));
}

std::optional<float> CreakOf(const Pace& pace) {
    if (pace.crouching || pace.speed < pace.walk * kSoftly) {
        return std::nullopt;
    }
    return std::clamp((pace.speed - pace.walk) / std::max(pace.run - pace.walk, 0.01f), 0.0f, 1.0f);
}

std::optional<Creak> WalkOverFloors(ecs::World& world, const glm::vec3& feet, const Pace& pace) {
    const std::optional<float> hard = CreakOf(pace);
    bool gives = false;
    world.Each<CreakingFloor>([&](ecs::Entity /*entity*/, CreakingFloor& floor) {
        if (floor.given) {
            floor.given = IsOn(floor, feet, kLeave);
        } else if (hard.has_value() && IsOn(floor, feet)) {
            floor.given = true;
            gives = true;
        }
    });
    if (!gives) {
        return std::nullopt;
    }
    return Creak{.volume = glm::mix(kWalking.volume, kRunning.volume, *hard),
                 .reach = glm::mix(kWalking.reach, kRunning.reach, *hard)};
}

} // namespace game
