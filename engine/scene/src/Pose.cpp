// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Pose.hpp>
#include <daidalos/core/Assert.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace daidalos::animation {

namespace {

constexpr float kEpsilon = 1e-5f;

/// The rotation part of a model-space matrix, without its scale.
glm::quat RotationOf(const glm::mat4& matrix) {
    const glm::mat3 basis(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                          glm::normalize(glm::vec3(matrix[2])));
    return glm::normalize(glm::quat_cast(basis));
}

/// The model-space rotation of a node's parent, or none for a root.
glm::quat ParentRotation(std::span<const glm::mat4> model, std::span<const std::int32_t> parents, std::uint32_t node) {
    const std::int32_t parent = parents[node];
    return parent == kNoParent ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f)
                               : RotationOf(model[static_cast<std::size_t>(parent)]);
}

/// Turns a node by a rotation in model space, applied on top of its own: its local rotation changes so that its
/// model-space rotation becomes delta times what it was.
void TurnInModelSpace(std::span<math::Transform> local, std::span<const glm::mat4> model,
                      std::span<const std::int32_t> parents, std::uint32_t node, const glm::quat& delta) {
    const glm::quat parent = ParentRotation(model, parents, node);
    const glm::quat global = parent * local[node].rotation;
    local[node].rotation = glm::normalize(glm::inverse(parent) * (delta * global));
}

glm::vec3 PositionOf(const glm::mat4& matrix) {
    return glm::vec3(matrix[3]);
}

/// The rotation that turns direction from onto direction to, both of unit length.
glm::quat Between(const glm::vec3& from, const glm::vec3& to) {
    const float cosine = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
    if (cosine > 1.0f - kEpsilon) {
        return {1.0f, 0.0f, 0.0f, 0.0f};
    }
    glm::vec3 axis = glm::cross(from, to);
    if (glm::length(axis) < kEpsilon) {
        // Opposite: any axis across them.
        axis = glm::cross(from, std::abs(from.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f));
    }
    return glm::angleAxis(std::acos(cosine), glm::normalize(axis));
}

/// Whether p is inside the circle through a, b and c.
bool InCircumcircle(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 p) {
    const glm::vec2 ap = a - p;
    const glm::vec2 bp = b - p;
    const glm::vec2 cp = c - p;
    const float determinant = (glm::dot(ap, ap) * ((bp.x * cp.y) - (cp.x * bp.y))) -
                              (glm::dot(bp, bp) * ((ap.x * cp.y) - (cp.x * ap.y))) +
                              (glm::dot(cp, cp) * ((ap.x * bp.y) - (bp.x * ap.y)));
    const float orientation = ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
    return orientation > 0.0f ? determinant > kEpsilon : determinant < -kEpsilon;
}

/// Barycentric coordinates of p in a triangle, or none when it is flat.
std::optional<glm::vec3> Barycentric(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 p) {
    const glm::vec2 v0 = b - a;
    const glm::vec2 v1 = c - a;
    const glm::vec2 v2 = p - a;
    const float denominator = (v0.x * v1.y) - (v1.x * v0.y);
    if (std::abs(denominator) < kEpsilon) {
        return std::nullopt;
    }
    const float v = ((v2.x * v1.y) - (v1.x * v2.y)) / denominator;
    const float w = ((v0.x * v2.y) - (v2.x * v0.y)) / denominator;
    return glm::vec3(1.0f - v - w, v, w);
}

} // namespace

void ModelSpace(std::span<const math::Transform> local, std::span<const std::int32_t> parents,
                std::span<glm::mat4> model) {
    DAI_ASSERT(local.size() == parents.size() && model.size() == local.size(), "A pose needs a parent per node");
    for (std::size_t node = 0; node < local.size(); ++node) {
        const glm::mat4 own = math::ToMatrix(local[node]);
        const std::int32_t parent = parents[node];
        DAI_ASSERT(parent < static_cast<std::int32_t>(node), "Parents come before their children");
        model[node] = parent == kNoParent ? own : model[static_cast<std::size_t>(parent)] * own;
    }
}

BlendSpace MakeBlendSpace(std::vector<BlendPoint> points) {
    BlendSpace space;
    space.points = std::move(points);
    const auto& p = space.points;
    const bool flat = std::ranges::all_of(
        p, [&](const BlendPoint& point) { return std::abs(point.position.y - p.front().position.y) < kEpsilon; });
    if (p.size() < 3 || flat) {
        return space;
    }
    // Delaunay by brute force: a triangle whose circle holds no other point. Spaces have a dozen points at most.
    const auto count = static_cast<std::uint32_t>(p.size());
    for (std::uint32_t a = 0; a < count; ++a) {
        for (std::uint32_t b = a + 1; b < count; ++b) {
            for (std::uint32_t c = b + 1; c < count; ++c) {
                const glm::vec2 pa = p[a].position;
                const glm::vec2 pb = p[b].position;
                const glm::vec2 pc = p[c].position;
                const float area = ((pb.x - pa.x) * (pc.y - pa.y)) - ((pc.x - pa.x) * (pb.y - pa.y));
                if (std::abs(area) < kEpsilon) {
                    continue;
                }
                bool empty = true;
                for (std::uint32_t other = 0; other < count && empty; ++other) {
                    if (other != a && other != b && other != c) {
                        empty = !InCircumcircle(pa, pb, pc, p[other].position);
                    }
                }
                if (empty) {
                    space.triangles.push_back({a, b, c});
                }
            }
        }
    }
    return space;
}

std::vector<BlendWeight> BlendWeights(const BlendSpace& space, glm::vec2 at) {
    const auto& points = space.points;
    if (points.empty()) {
        return {};
    }
    if (points.size() == 1) {
        return {{0, 1.0f}};
    }
    if (space.OneDimensional()) {
        // The nearest point below and above along x.
        std::optional<std::size_t> below;
        std::optional<std::size_t> above;
        for (std::size_t index = 0; index < points.size(); ++index) {
            const float x = points[index].position.x;
            if (x <= at.x && (!below || x > points[*below].position.x)) {
                below = index;
            }
            if (x >= at.x && (!above || x < points[*above].position.x)) {
                above = index;
            }
        }
        if (!below) {
            return {{*above, 1.0f}};
        }
        if (!above || *above == *below) {
            return {{*below, 1.0f}};
        }
        const float span = points[*above].position.x - points[*below].position.x;
        const float t = span > kEpsilon ? (at.x - points[*below].position.x) / span : 0.0f;
        return {{*below, 1.0f - t}, {*above, t}};
    }
    for (const auto& triangle : space.triangles) {
        const std::optional<glm::vec3> weights =
            Barycentric(points[triangle[0]].position, points[triangle[1]].position, points[triangle[2]].position, at);
        if (weights && weights->x >= -kEpsilon && weights->y >= -kEpsilon && weights->z >= -kEpsilon) {
            const glm::vec3 clamped = glm::max(*weights, glm::vec3(0.0f));
            const float sum = clamped.x + clamped.y + clamped.z;
            return {{triangle[0], clamped.x / sum}, {triangle[1], clamped.y / sum}, {triangle[2], clamped.z / sum}};
        }
    }
    // Outside: the nearest point of the triangles' edges.
    float nearest = std::numeric_limits<float>::max();
    std::vector<BlendWeight> best;
    for (const auto& triangle : space.triangles) {
        for (int edge = 0; edge < 3; ++edge) {
            const std::uint32_t a = triangle[static_cast<std::size_t>(edge)];
            const std::uint32_t b = triangle[static_cast<std::size_t>((edge + 1) % 3)];
            const glm::vec2 pa = points[a].position;
            const glm::vec2 pb = points[b].position;
            const glm::vec2 along = pb - pa;
            const float t =
                glm::clamp(glm::dot(at - pa, along) / std::max(glm::dot(along, along), kEpsilon), 0.0f, 1.0f);
            const float distance = glm::distance(at, pa + (along * t));
            if (distance < nearest) {
                nearest = distance;
                best = {{a, 1.0f - t}, {b, t}};
            }
        }
    }
    return best;
}

void BlendInto(std::span<math::Transform> a, std::span<const math::Transform> b, std::span<const float> mask,
               float weight) {
    for (std::size_t node = 0; node < a.size(); ++node) {
        const float w = weight * (mask.empty() ? 1.0f : mask[node]);
        if (w > 0.0f) {
            a[node] = Blend(a[node], b[node], std::min(w, 1.0f));
        }
    }
}

void AddOnto(std::span<math::Transform> a, std::span<const math::Transform> b,
             std::span<const math::Transform> reference, std::span<const float> mask, float weight) {
    const glm::quat identity(1.0f, 0.0f, 0.0f, 0.0f);
    for (std::size_t node = 0; node < a.size(); ++node) {
        const float w = weight * (mask.empty() ? 1.0f : mask[node]);
        if (w <= 0.0f) {
            continue;
        }
        const glm::quat delta = glm::normalize(glm::inverse(reference[node].rotation) * b[node].rotation);
        a[node].rotation = glm::normalize(a[node].rotation * glm::slerp(identity, delta, w));
        a[node].translation += (b[node].translation - reference[node].translation) * w;
        a[node].scale *=
            glm::mix(glm::vec3(1.0f), b[node].scale / glm::max(reference[node].scale, glm::vec3(kEpsilon)), w);
    }
}

std::vector<float> MaskFrom(std::span<const std::int32_t> parents, std::span<const std::string> names,
                            std::span<const std::string> roots) {
    std::vector<float> mask(parents.size(), 0.0f);
    for (std::size_t node = 0; node < parents.size(); ++node) {
        const bool root = node < names.size() && std::ranges::find(roots, names[node]) != roots.end();
        const std::int32_t parent = parents[node];
        // Parents come first, so a parent's weight is known.
        if (root || (parent != kNoParent && mask[static_cast<std::size_t>(parent)] > 0.0f)) {
            mask[node] = 1.0f;
        }
    }
    return mask;
}

void MoveNode(std::span<math::Transform> local, std::span<const std::int32_t> parents, std::uint32_t node,
              const glm::vec3& to, float weight) {
    std::vector<glm::mat4> model(local.size());
    ModelSpace(local, parents, model);
    const std::int32_t parent = parents[node];
    const glm::mat4 above = parent == kNoParent ? glm::mat4(1.0f) : model[static_cast<std::size_t>(parent)];
    const glm::vec3 goes = (to - PositionOf(model[node])) * glm::clamp(weight, 0.0f, 1.0f);
    local[node].translation += glm::vec3(glm::inverse(above) * glm::vec4(goes, 0.0f));
}

// How much of its length a chain reaches with before its root goes along.
constexpr float kReachesStraight = 0.97f;

void SolveTwoBone(std::span<math::Transform> local, std::span<const std::int32_t> parents, std::uint32_t root,
                  std::uint32_t middle, std::uint32_t end, const glm::vec3& target, const glm::vec3& pole, float weight,
                  float rootGoes) {
    weight = glm::clamp(weight, 0.0f, 1.0f);
    if (weight <= 0.0f) {
        return;
    }
    const math::Transform rootBefore = local[root];
    const math::Transform middleBefore = local[middle];
    std::vector<glm::mat4> model(local.size());
    ModelSpace(local, parents, model);
    glm::vec3 a = PositionOf(model[root]);
    glm::vec3 b = PositionOf(model[middle]);
    const glm::vec3 c = PositionOf(model[end]);
    const float lab = glm::distance(a, b);
    const float lcb = glm::distance(c, b);
    if (lab < kEpsilon || lcb < kEpsilon) {
        return;
    }
    if (rootGoes > 0.0f) {
        // It goes before the arm is quite straight.
        const float missing = glm::distance(target, a) - ((lab + lcb) * kReachesStraight);
        if (missing > 0.0f) {
            const glm::vec3 goes = glm::normalize(target - a) * std::min(missing, rootGoes);
            const std::int32_t parent = parents[root];
            const glm::mat4 above = parent == kNoParent ? glm::mat4(1.0f) : model[static_cast<std::size_t>(parent)];
            local[root].translation += glm::vec3(glm::inverse(above) * glm::vec4(goes, 0.0f));
            ModelSpace(local, parents, model);
            a += goes;
            b += goes;
        }
    }
    // Where the middle joint goes: on the triangle of the two bones and the reach, on the pole's side of the line
    // to the target. Then the first bone turns onto it, and the second onto the target.
    const float lat = glm::clamp(glm::distance(target, a), std::abs(lab - lcb) + 1e-3f, lab + lcb - 1e-3f);
    glm::vec3 toward = target - a;
    if (glm::length(toward) < kEpsilon) {
        toward = c - a;
    }
    const glm::vec3 direction = glm::normalize(toward);
    const auto across = [&direction](const glm::vec3& v) { return v - (direction * glm::dot(v, direction)); };
    glm::vec3 bend = across(pole - a);
    if (glm::length(bend) < kEpsilon) {
        bend = across(b - a);
    }
    if (glm::length(bend) < kEpsilon) {
        bend = across(std::abs(direction.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f));
    }
    bend = glm::normalize(bend);
    const float cosine = glm::clamp(((lab * lab) + (lat * lat) - (lcb * lcb)) / (2.0f * lab * lat), -1.0f, 1.0f);
    const float sine = std::sqrt(std::max(0.0f, 1.0f - (cosine * cosine)));
    const glm::vec3 middleAt = a + (lab * ((cosine * direction) + (sine * bend)));
    const glm::vec3 endAt = a + (direction * lat);
    TurnInModelSpace(local, model, parents, root, Between(glm::normalize(b - a), glm::normalize(middleAt - a)));
    ModelSpace(local, parents, model);
    const glm::vec3 middleNow = PositionOf(model[middle]);
    TurnInModelSpace(local, model, parents, middle,
                     Between(glm::normalize(PositionOf(model[end]) - middleNow), glm::normalize(endAt - middleNow)));
    if (weight < 1.0f) {
        local[root] = Blend(rootBefore, local[root], weight);
        local[middle] = Blend(middleBefore, local[middle], weight);
    }
}

void LookAt(std::span<math::Transform> local, std::span<const std::int32_t> parents, std::span<const LookJoint> chain,
            const glm::vec3& forward, const glm::vec3& target, float maxAngle, float weight) {
    weight = glm::clamp(weight, 0.0f, 1.0f);
    if (chain.empty() || weight <= 0.0f) {
        return;
    }
    std::vector<glm::mat4> model(local.size());
    ModelSpace(local, parents, model);
    const std::uint32_t head = chain.back().node;
    const glm::vec3 eye = PositionOf(model[head]);
    const glm::vec3 facing = glm::normalize(glm::vec3(model[head] * glm::vec4(forward, 0.0f)));
    const glm::vec3 toward = target - eye;
    if (glm::length(toward) < kEpsilon) {
        return;
    }
    // The whole turn, limited, shared along the chain: each joint takes its share of what is left.
    const glm::quat whole = Between(facing, glm::normalize(toward));
    const float turn = glm::angle(whole);
    const float allowed = std::min(turn, maxAngle) * weight;
    const glm::vec3 axis = turn > kEpsilon ? glm::axis(whole) : glm::vec3(0.0f, 1.0f, 0.0f);
    float left = allowed;
    float shares = 0.0f;
    for (const LookJoint& joint : chain) {
        shares += joint.share;
    }
    for (const LookJoint& joint : chain) {
        const float part = shares > kEpsilon ? left * (joint.share / shares) : 0.0f;
        shares -= joint.share;
        left -= part;
        ModelSpace(local, parents, model);
        TurnInModelSpace(local, model, parents, joint.node, glm::angleAxis(part, axis));
    }
}

void EventsPassed(std::span<const ClipEvent> events, float from, float to, bool wrapped,
                  std::vector<std::string>& passed) {
    // In the order they happen: across a loop, the end of the cycle before its start.
    for (const ClipEvent& event : events) {
        if (event.time > from && (wrapped || event.time <= to)) {
            passed.push_back(event.name);
        }
    }
    if (wrapped) {
        for (const ClipEvent& event : events) {
            if (event.time <= to) {
                passed.push_back(event.name);
            }
        }
    }
}

} // namespace daidalos::animation
