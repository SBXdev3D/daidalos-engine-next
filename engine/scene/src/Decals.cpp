// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Decals.hpp>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace daidalos::scene {

glm::mat3 DecalFrame(const glm::vec3& normal, const std::optional<glm::vec3>& along, float angle) {
    // A surface with no way out of it faces up.
    const float length = glm::length(normal);
    const glm::vec3 out = length > 1e-4f ? normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
    if (along.has_value()) {
        // What is left of the way once what goes into the surface is taken off.
        const glm::vec3 flat = *along - (out * glm::dot(*along, out));
        if (glm::length(flat) > 1e-3f) {
            const glm::vec3 right = glm::normalize(flat);
            return {right, glm::cross(out, right), out};
        }
    }
    const glm::vec3 helper = std::abs(out.y) < 0.95f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(helper, out));
    const glm::vec3 up = glm::cross(out, right);
    const glm::vec3 turned = (right * std::cos(angle)) + (up * std::sin(angle));
    return {turned, glm::cross(out, turned), out};
}

float DecalGrowth(float age, float grow, float from) {
    if (grow <= 0.0f) {
        return 1.0f;
    }
    const float left = 1.0f - std::clamp(age / grow, 0.0f, 1.0f);
    const float start = std::clamp(from, 0.0f, 1.0f);
    return start + ((1.0f - start) * (1.0f - (left * left)));
}

bool ClearOfMarks(std::span<const glm::vec3> marks, const glm::vec3& point, float spacing) {
    return std::ranges::none_of(marks, [&](const glm::vec3& mark) { return glm::distance(mark, point) < spacing; });
}

} // namespace daidalos::scene
