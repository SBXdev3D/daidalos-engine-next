// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Wounds.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <limits>
#include <string>

namespace sandbox {

BodyZone ZoneOfBone(std::string_view name) {
    std::string lower(name);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto has = [&lower](std::string_view part) { return lower.find(part) != std::string::npos; };
    if (has("head") || has("neck")) {
        return BodyZone::Head;
    }
    constexpr std::array<std::string_view, 6> kLeg{"leg", "thigh", "calf", "foot", "toe", "ball"};
    if (std::ranges::any_of(kLeg, has)) {
        return BodyZone::Leg;
    }
    constexpr std::array<std::string_view, 9> kArm{"arm",   "hand",   "shoulder", "clavicle", "thumb",
                                                   "index", "middle", "ring",     "pinky"};
    if (std::ranges::any_of(kArm, has)) {
        return BodyZone::Arm;
    }
    return BodyZone::Torso;
}

float ZoneDamage(BodyZone zone) {
    switch (zone) {
    case BodyZone::Head:
        return 3.0f;
    case BodyZone::Arm:
        return 0.5f;
    case BodyZone::Leg:
        return 0.6f;
    case BodyZone::Torso:
        break;
    }
    return 1.0f;
}

float ZoneFlinch(BodyZone zone) {
    switch (zone) {
    case BodyZone::Head:
        return 0.9f;
    case BodyZone::Arm:
        return 0.3f;
    case BodyZone::Leg:
        return 0.6f;
    case BodyZone::Torso:
        break;
    }
    return 0.5f;
}

std::int64_t NearestJoint(std::span<const glm::vec3> joints, const glm::vec3& point) {
    std::int64_t nearest = -1;
    float best = std::numeric_limits<float>::max();
    for (std::size_t index = 0; index < joints.size(); ++index) {
        const float distance = glm::distance(joints[index], point);
        if (distance < best) {
            best = distance;
            nearest = static_cast<std::int64_t>(index);
        }
    }
    return nearest;
}

} // namespace sandbox
