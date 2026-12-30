// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace sandbox {

/// Where a shot lands on a body (ADR-0146).
enum class BodyZone : std::uint8_t { Torso, Head, Arm, Leg };

/// The zone of a bone, by its name, for the Mixamo rigs (mixamorig:LeftUpLeg) and the Unreal mannequin's names
/// (thigh_l) alike: the head and neck, the arms from the upper arm to the fingers, the legs from the hip to the toes,
/// and the torso for the rest.
[[nodiscard]] BodyZone ZoneOfBone(std::string_view name);

/// How much of a weapon's damage a zone takes: three times in the head, half in an arm.
[[nodiscard]] float ZoneDamage(BodyZone zone);

/// Seconds a wound in a zone stops a zombie: a head shot rocks it longest.
[[nodiscard]] float ZoneFlinch(BodyZone zone);

/// The joint nearest a point, among joints in the world: its index, or none when there are none.
[[nodiscard]] std::int64_t NearestJoint(std::span<const glm::vec3> joints, const glm::vec3& point);

/// The joint a shot goes through, among joints in the world, from the point where it meets the body's outline along
/// a direction of length one: the one nearest its line, the nearer to the point among those as near (ADR-0221). A
/// head held forward is not found by a shot at the chest under it. Its index, or none when there are none.
[[nodiscard]] std::int64_t JointShot(std::span<const glm::vec3> joints, const glm::vec3& point,
                                     const glm::vec3& direction);

/// A weak point on a body (ADR-0165): its middle, in the world, how near it a shot must pass, and the way it
/// faces, out of the body, of length one (none: every way).
struct WeakPoint {
    glm::vec3 middle{0.0f};
    float radius = 0.0f;
    glm::vec3 out{0.0f};
};

/// The weak point a shot finds, fired from a point along a direction of length one: the first on its way among
/// those it passes near enough. One that faces away from the shot is not found: the body is in the way.
[[nodiscard]] std::optional<std::size_t> WeakPointShot(std::span<const WeakPoint> points, const glm::vec3& from,
                                                       const glm::vec3& direction);

/// The parts a shot can take off a body (ADR-0147), as the cutting script names its meshes: "<mesh>.<part>".
enum class BodyPart : std::uint8_t {
    Head,
    UpperArmLeft,
    ForearmLeft,
    UpperArmRight,
    ForearmRight,
    ThighLeft,
    ShinLeft,
    ThighRight,
    ShinRight,
};
inline constexpr std::size_t kBodyParts = 9;

/// The part's name in the meshes' names: "head", "upperarm_l", "shin_r".
[[nodiscard]] std::string_view PartName(BodyPart part);

/// The part a bone belongs to, for both rigs' names; none for the torso's bones.
[[nodiscard]] std::optional<BodyPart> PartOfBone(std::string_view bone);

/// The part and those hanging from it, which come off with it: an upper arm takes its forearm.
[[nodiscard]] std::vector<BodyPart> PartsFrom(BodyPart part);

/// The flesh that closes a part where another came off it (ADR-0227): a mesh of its own, "<mesh>.<part>|<beyond>",
/// where one of the two may be the torso (none).
struct CutEnd {
    std::optional<BodyPart> part;
    std::optional<BodyPart> beyond;

    [[nodiscard]] bool operator==(const CutEnd&) const = default;
};

/// The cut end a mesh's name says, or none: a part's own mesh, or a name that is not a part's.
[[nodiscard]] std::optional<CutEnd> CutEndOf(std::string_view mesh);

/// Whether a cut end shows, on something that has these parts and no others: its part is there, and what was beyond
/// it is not. On a whole body the two hide it between them, and at a bent joint it would come through the skin.
[[nodiscard]] bool ShowsCutEnd(const CutEnd& end, bool torso, const std::array<bool, kBodyParts>& there);

/// The damage, of what its shots dealt, that takes a part off: a few handgun shots for a forearm, more for a thigh,
/// two head shots for the head.
[[nodiscard]] float SeverDamage(BodyPart part);

/// How hard blood leaves a neck so many seconds after its head burst (ADR-0232), from 0 to 1: with each beat of a heart
/// that slows and fails, and nothing from kNeckBleeds on.
[[nodiscard]] float NeckJet(float since);
inline constexpr float kNeckBleeds = 6.0f;

} // namespace sandbox
