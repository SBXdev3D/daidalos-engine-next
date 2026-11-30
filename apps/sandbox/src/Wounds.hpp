// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/vec3.hpp>

#include <cstdint>
#include <span>
#include <string_view>

namespace sandbox {

/// Where a shot lands on a body (ADR-0146).
enum class BodyZone : std::uint8_t { Torso, Head, Arm, Leg };

/// The zone of a bone, by its name, for the Mixamo rigs (mixamorig:LeftUpLeg) and the Unreal mannequin's names
/// (thigh_l) alike: the head and neck, the arms from the shoulder to the fingers, the legs from the hip to the toes,
/// and the torso for the rest.
[[nodiscard]] BodyZone ZoneOfBone(std::string_view name);

/// How much of a weapon's damage a zone takes: three times in the head, half in an arm.
[[nodiscard]] float ZoneDamage(BodyZone zone);

/// Seconds a wound in a zone stops a zombie: a head shot rocks it longest.
[[nodiscard]] float ZoneFlinch(BodyZone zone);

/// The joint nearest a point, among joints in the world: its index, or none when there are none.
[[nodiscard]] std::int64_t NearestJoint(std::span<const glm::vec3> joints, const glm::vec3& point);

} // namespace sandbox
