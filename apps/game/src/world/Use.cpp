// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Use.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace game {

namespace {

// Radians a meter nearer is worth, between two things as near the middle of the view.
constexpr float kNearerCounts = 0.05f;

} // namespace

std::vector<std::size_t> InReach(std::span<const Usable> things, const glm::vec3& eye, const glm::vec3& look) {
    std::vector<std::pair<float, std::size_t>> found;
    for (std::size_t index = 0; index < things.size(); ++index) {
        const Usable& thing = things[index];
        const glm::vec3 to = thing.place - eye;
        const float distance = glm::length(to);
        if (thing.kind == UseKind::None || distance > thing.reach) {
            continue;
        }
        // Inside the thing, any way is towards it.
        float off = 0.0f;
        if (distance > thing.radius) {
            const float angle = std::acos(std::clamp(glm::dot(to / distance, look), -1.0f, 1.0f));
            off = std::max(angle - std::asin(thing.radius / distance), 0.0f);
        }
        if (off <= kUseCone) {
            found.emplace_back(off + (distance * kNearerCounts), index);
        }
    }
    std::ranges::sort(found);
    std::vector<std::size_t> order;
    order.reserve(found.size());
    for (const auto& [score, index] : found) {
        order.push_back(index);
    }
    return order;
}

float FromLeaf(const OpenLeaf& leaf, const glm::vec3& place) {
    const glm::vec3 along = glm::angleAxis(leaf.turned, glm::vec3(0.0f, 1.0f, 0.0f)) * leaf.shut;
    glm::vec3 from = place - leaf.hinge;
    from.y = 0.0f;
    return glm::length(from - (along * std::clamp(glm::dot(from, along), 0.0f, leaf.length)));
}

float TurnedBy(float swing, float fraction) {
    return swing * fraction * fraction * (3.0f - 2.0f * fraction);
}

float FractionTurned(float swing, float turned) {
    const float part = swing > 0.0f ? std::clamp(turned / swing, 0.0f, 1.0f) : 0.0f;
    return 0.5f - std::sin(std::asin(1.0f - (2.0f * part)) / 3.0f);
}

float HeldTurn(const glm::vec3& hinge, const glm::vec3& taken, const glm::vec3& wanted, float turned, float sign,
               float swing) {
    // Seen from above, turning about the upright.
    const auto angle = [&hinge](const glm::vec3& place) { return std::atan2(hinge.z - place.z, place.x - hinge.x); };
    const float since = std::remainder(angle(wanted) - angle(taken), glm::two_pi<float>());
    return std::clamp(turned + (since * sign), 0.0f, swing);
}

bool InLeafsWay(const OpenLeaf& leaf, const glm::vec3& place, float radius) {
    const float turned = std::abs(leaf.turned);
    if (turned <= 0.0f) {
        return false;
    }
    // Seen from above, with the leaf's shut way as x and the side it stands open on as y.
    const glm::vec3 side = glm::cross(glm::vec3(0.0f, leaf.turned > 0.0f ? 1.0f : -1.0f, 0.0f), leaf.shut);
    const glm::vec3 from = place - leaf.hinge;
    const float x = glm::dot(from, leaf.shut);
    const float y = glm::dot(from, side);
    const float distance = std::sqrt((x * x) + (y * y));
    if (distance > leaf.length + radius || y < -radius) {
        return false;
    }
    // Behind the open leaf, it swings away from them.
    const float margin = distance > radius ? std::asin(radius / distance) : 3.2f;
    return std::atan2(y, x) <= turned + margin;
}

bool GoesThrough(std::span<const glm::vec3> way, const glm::vec3& hinge, const glm::vec3& middle, float margin) {
    // Seen from above, along the doorway's line (x, from its middle) and across it (y).
    glm::vec3 along = middle - hinge;
    along.y = 0.0f;
    const float half = glm::length(along);
    if (half <= 0.0f || way.empty()) {
        return false;
    }
    along /= half;
    const glm::vec3 across = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), along);
    const auto seen = [&](const glm::vec3& place) {
        const glm::vec3 from = place - middle;
        return std::pair{glm::dot(from, along), glm::dot(from, across)};
    };
    const float width = half + margin;
    auto [x, y] = seen(way.front());
    if (std::abs(x) <= width && std::abs(y) <= margin) {
        return true;
    }
    for (const glm::vec3& place : way.subspan(1)) {
        const auto [nextX, nextY] = seen(place);
        // Crossing the line between two places: where, along it.
        if ((y < 0.0f) != (nextY < 0.0f)) {
            const float crossing = x + ((nextX - x) * y / (y - nextY));
            if (std::abs(crossing) <= width) {
                return true;
            }
        }
        x = nextX;
        y = nextY;
    }
    return false;
}

bool InFurniture(const glm::vec3& at, const glm::vec3& low, const glm::vec3& high) {
    return at.x >= low.x && at.x <= high.x && at.z >= low.z && at.z <= high.z && at.y >= low.y &&
           at.y <= high.y - kOnTop;
}

std::optional<std::size_t> LookedAt(std::span<const glm::vec3> places, const glm::vec3& eye, const glm::vec3& look) {
    std::optional<std::size_t> best;
    float most = 0.0f;
    for (std::size_t index = 0; index < places.size(); ++index) {
        const glm::vec3 to = places[index] - eye;
        const float along = glm::dot(to, look) / std::max(glm::length(to), 1e-4f);
        if (!best.has_value() || along > most) {
            best = index;
            most = along;
        }
    }
    return best;
}

bool IsTouched(UseKind kind) {
    switch (kind) {
    case UseKind::None:
    case UseKind::Examine:
    case UseKind::Lift:
    case UseKind::Drop:
    case UseKind::Push:
    case UseKind::Climb:
        return false;
    default:
        return true;
    }
}

} // namespace game
