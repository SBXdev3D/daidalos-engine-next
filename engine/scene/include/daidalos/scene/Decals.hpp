// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <optional>
#include <span>

namespace daidalos::scene {

/// The frame of a decal on a surface (ADR-0060): its X and Y along the surface, its Z out of it, each of length 1.
/// Its X lies along `along` as nearly as the surface lets it (ADR-0185), for a mark that has a way, as what a shot
/// throws on the wall behind. With none, or one that goes straight into the surface, the image is turned by angle,
/// in radians, about Z.
[[nodiscard]] glm::mat3 DecalFrame(const glm::vec3& normal, const std::optional<glm::vec3>& along, float angle);

/// How much of its size a decal that grows has, `age` seconds after it was made (ADR-0185): from `from` to 1 over
/// `grow` seconds, fast at first and slower as it ends, as a pool spreads. 1 for a decal that does not grow.
[[nodiscard]] float DecalGrowth(float age, float grow, float from);

/// Whether a point is `spacing` meters or more from each of the marks: where one more can be left.
[[nodiscard]] bool ClearOfMarks(std::span<const glm::vec3> marks, const glm::vec3& point, float spacing);

} // namespace daidalos::scene
