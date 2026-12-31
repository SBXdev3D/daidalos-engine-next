// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Wounds.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <limits>
#include <string>

namespace sandbox {

BodyZone ZoneOfBone(std::string_view name) {
    std::string lower(name);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto has = [&lower](std::string_view part) { return lower.find(part) != std::string::npos; };
    if (has("head") || has("neck") || has("jaw")) {
        return BodyZone::Head;
    }
    // A dog's ankles and paws are its legs' too (ADR-0149).
    constexpr std::array<std::string_view, 7> kLeg{"leg", "thigh", "calf", "foot", "toe", "ball", "ankle"};
    if (std::ranges::any_of(kLeg, has)) {
        return BodyZone::Leg;
    }
    // Not the collarbones, "clavicle" and Mixamo's "Shoulder": they lie in the chest (ADR-0221).
    constexpr std::array<std::string_view, 9> kArm{"arm",  "hand",  "thumb", "index", "middle",
                                                   "ring", "pinky", "wrist", "finger"};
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

std::int64_t JointShot(std::span<const glm::vec3> joints, const glm::vec3& point, const glm::vec3& direction) {
    constexpr float kDepth = 0.25f; // What a metre further along the line counts, beside a metre off it.
    std::int64_t found = -1;
    float least = std::numeric_limits<float>::max();
    for (std::size_t index = 0; index < joints.size(); ++index) {
        const glm::vec3 to = joints[index] - point;
        const float along = glm::dot(to, direction);
        const float away = glm::length(to - (direction * along)) + (std::abs(along) * kDepth);
        if (away < least) {
            least = away;
            found = static_cast<std::int64_t>(index);
        }
    }
    return found;
}

std::optional<std::size_t> WeakPointShot(std::span<const WeakPoint> points, const glm::vec3& from,
                                         const glm::vec3& direction) {
    // A shot that goes the way a weak point faces, to within some 70 degrees, comes through the body.
    constexpr float kFromBehind = 0.35f;
    std::optional<std::size_t> found;
    float first = std::numeric_limits<float>::max();
    for (std::size_t index = 0; index < points.size(); ++index) {
        const WeakPoint& point = points[index];
        const float along = glm::dot(point.middle - from, direction);
        if (point.radius <= 0.0f || along <= 0.0f || along >= first ||
            glm::distance(from + (direction * along), point.middle) > point.radius ||
            glm::dot(point.out, direction) > kFromBehind) {
            continue;
        }
        found = index;
        first = along;
    }
    return found;
}

std::string_view PartName(BodyPart part) {
    constexpr std::array<std::string_view, kBodyParts> kNames{
        "head", "upperarm_l", "forearm_l", "upperarm_r", "forearm_r", "thigh_l", "shin_l", "thigh_r", "shin_r"};
    return kNames[static_cast<std::size_t>(part)];
}

std::optional<BodyPart> PartOfBone(std::string_view bone) {
    std::string lower(bone);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto has = [&lower](std::string_view part) { return lower.find(part) != std::string::npos; };
    // The side: the mannequin's suffix, or Mixamo's prefix.
    const bool left = lower.ends_with("_l") || has(":left") || lower.starts_with("left");
    const bool right = lower.ends_with("_r") || has(":right") || lower.starts_with("right");
    if (has("head") || has("neck") || has("jaw")) {
        return BodyPart::Head;
    }
    if (!left && !right) {
        return std::nullopt;
    }
    const auto sided = [left](BodyPart leftPart, BodyPart rightPart) { return left ? leftPart : rightPart; };
    if (has("forearm") || has("lowerarm") || has("hand") || has("thumb") || has("index") || has("middle") ||
        has("ring") || has("pinky")) {
        return sided(BodyPart::ForearmLeft, BodyPart::ForearmRight);
    }
    if (has("upperarm") || (has("arm") && !has("shoulder"))) {
        return sided(BodyPart::UpperArmLeft, BodyPart::UpperArmRight);
    }
    if (has("upleg") || has("thigh")) {
        return sided(BodyPart::ThighLeft, BodyPart::ThighRight);
    }
    if (has("calf") || has("leg") || has("foot") || has("toe") || has("ball")) {
        return sided(BodyPart::ShinLeft, BodyPart::ShinRight);
    }
    return std::nullopt;
}

std::vector<BodyPart> PartsFrom(BodyPart part) {
    switch (part) {
    case BodyPart::UpperArmLeft:
        return {BodyPart::UpperArmLeft, BodyPart::ForearmLeft};
    case BodyPart::UpperArmRight:
        return {BodyPart::UpperArmRight, BodyPart::ForearmRight};
    case BodyPart::ThighLeft:
        return {BodyPart::ThighLeft, BodyPart::ShinLeft};
    case BodyPart::ThighRight:
        return {BodyPart::ThighRight, BodyPart::ShinRight};
    default:
        return {part};
    }
}

std::optional<CutEnd> CutEndOf(std::string_view mesh) {
    const std::size_t bar = mesh.rfind('|');
    if (bar == std::string_view::npos) {
        return std::nullopt;
    }
    const std::size_t dot = mesh.substr(0, bar).rfind('.');
    if (dot == std::string_view::npos) {
        return std::nullopt;
    }
    CutEnd end;
    const auto read = [](std::string_view name, std::optional<BodyPart>& part) {
        for (std::size_t index = 0; index < kBodyParts; ++index) {
            if (name == PartName(static_cast<BodyPart>(index))) {
                part = static_cast<BodyPart>(index);
                return true;
            }
        }
        return name == "torso";
    };
    if (!read(mesh.substr(dot + 1, bar - dot - 1), end.part) || !read(mesh.substr(bar + 1), end.beyond)) {
        return std::nullopt;
    }
    return end;
}

bool ShowsCutEnd(const CutEnd& end, bool torso, const std::array<bool, kBodyParts>& there) {
    const auto has = [&](std::optional<BodyPart> part) {
        return part ? there[static_cast<std::size_t>(*part)] : torso;
    };
    return has(end.part) && !has(end.beyond);
}

float SeverDamage(BodyPart part) {
    switch (part) {
    case BodyPart::Head:
        return 45.0f;
    case BodyPart::ForearmLeft:
    case BodyPart::ForearmRight:
        return 12.0f;
    case BodyPart::UpperArmLeft:
    case BodyPart::UpperArmRight:
        return 15.0f;
    case BodyPart::ShinLeft:
    case BodyPart::ShinRight:
        return 15.0f;
    case BodyPart::ThighLeft:
    case BodyPart::ThighRight:
        return 20.0f;
    }
    return 20.0f;
}

float NeckJet(float since) {
    if (since < 0.0f || since >= kNeckBleeds) {
        return 0.0f;
    }
    // The first beat is the burst's own, and the longest; each beat after it comes later than the last.
    constexpr float kFirst = 0.55f;
    constexpr float kSlows = 0.07f;
    float beat = kFirst;
    float into = since;
    while (into >= beat) {
        into -= beat;
        beat += kSlows;
    }
    const float left = 1.0f - (since / kNeckBleeds);
    const float phase = into / beat;
    return left * std::max(1.0f - (phase * 1.5f), 0.0f);
}

} // namespace sandbox
