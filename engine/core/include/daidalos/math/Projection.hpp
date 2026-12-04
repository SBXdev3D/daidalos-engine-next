// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace daidalos::math {

// Perspective projections for a camera looking down -Z (CONVENTIONS.md, section 5).
// Depth is reverse-Z in [0, 1]: the near plane maps to 1 and the far plane to 0, which spreads
// floating-point precision evenly over the depth range. Clip-space Y points up; the Vulkan
// renderer flips it once with a negative viewport height.

/// verticalFov in radians, aspect = width / height, 0 < nearPlane < farPlane.
[[nodiscard]] glm::mat4 PerspectiveReverseZ(float verticalFov, float aspect, float nearPlane, float farPlane);

/// Same as PerspectiveReverseZ with the far plane at infinity: depth tends to 0 with distance.
[[nodiscard]] glm::mat4 InfinitePerspectiveReverseZ(float verticalFov, float aspect, float nearPlane);

/// The point of a camera's space that shows at a place of its picture, a distance in front of the camera: place
/// goes from (0, 0) at the picture's top left to (1, 1) at its bottom right. It is how something is put in the
/// scene where an interface drawn over it expects it.
[[nodiscard]] glm::vec3 PointInView(glm::vec2 place, float verticalFov, float aspect, float distance);

/// The meters that the whole height of the picture shows, a distance in front of the camera.
[[nodiscard]] float HeightInView(float verticalFov, float distance);

} // namespace daidalos::math
