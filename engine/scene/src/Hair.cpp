// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Hair.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <unordered_map>

#include "RagdollBody.hpp"

namespace daidalos::scene {

namespace {

constexpr glm::vec3 kGravity{0.0f, -9.81f, 0.0f};
// The rates at which hair loses its speed to the air, and its speed past the hair above it: it swings once or twice,
// matted as it is, and does not whip itself up.
constexpr float kDrag = 0.7f;
constexpr float kRubsItself = 8.0f;
// The share of its holder's movement that hair is simply carried by. A run shakes a head harder than gravity pulls:
// with all of it felt, a ponytail stands on end.
constexpr float kCarried = 0.8f;
// How much of the way back to its rest a link goes in a sixtieth of a second, from the scalp to the tip.
constexpr std::array<float, 5> kStiffness{0.08f, 0.03f, 0.012f, 0.006f, 0.003f};
// Radians each link may bend from the one above it, from the scalp to the tip. Without this a lock folds back on itself
// when a head is thrown about, and one at the crown stands off the scalp in a loop.
constexpr std::array<float, 5> kMostBend{0.15f, 0.4f, 0.55f, 0.65f, 0.7f};
constexpr float kStep = 1.0f / 120.0f;
constexpr int kMostSteps = 8;
// Meters hair keeps from the skin and the floor, and the share of its slide that they stop in a step.
constexpr float kGap = 0.004f;
constexpr float kRub = 0.25f;
constexpr float kFastest = 12.0f;
// Meters what holds it moves in a frame for it to have been put elsewhere: the hair starts again from rest.
constexpr float kPutElsewhere = 0.6f;
constexpr int kSettles = 60;
// Meters a second under which hair is still, and the seconds of that after which it is left alone.
constexpr float kStillSpeed = 0.01f;
constexpr float kStillFor = 0.5f;
constexpr float kFloorWithin = 2.5f;

struct Placed {
    glm::vec3 position;
    glm::quat rotation;
    float scale;
};

Placed Between(const glm::mat4& from, const glm::mat4& to, float share) {
    const math::Transform a = Decompose(from);
    const math::Transform b = Decompose(to);
    return {glm::mix(a.translation, b.translation, share), glm::slerp(a.rotation, b.rotation, share), b.scale.x};
}

// A turn that brings one direction onto another.
glm::quat Onto(const glm::vec3& from, const glm::vec3& to) {
    const float cosine = glm::dot(from, to);
    if (cosine < -0.9999f) {
        const glm::vec3 other = std::abs(from.x) < 0.7f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        return glm::angleAxis(3.14159265f, glm::normalize(glm::cross(from, other)));
    }
    const glm::vec3 axis = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + cosine, axis.x, axis.y, axis.z));
}

glm::vec3 Unit(const glm::vec3& vector, const glm::vec3& otherwise) {
    const float length = glm::length(vector);
    return length > 1e-6f ? vector / length : otherwise;
}

// A direction, brought back to at most an angle from another.
glm::vec3 Within(const glm::vec3& direction, const glm::vec3& rest, float most) {
    const float cosine = glm::dot(direction, rest);
    if (cosine >= std::cos(most)) {
        return direction;
    }
    const glm::vec3 other = std::abs(rest.x) < 0.7f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 aside = Unit(direction - (rest * cosine), glm::normalize(glm::cross(rest, other)));
    return (rest * std::cos(most)) + (aside * std::sin(most));
}

// Where a chain is with every link as it rests.
void Rest(Hair::Chain& chain, const Placed& holder) {
    glm::vec3 at = holder.position;
    for (std::size_t link = 0; link < chain.nodes.size(); ++link) {
        at += holder.rotation * (chain.offsets[link] * holder.scale);
        chain.points[link] = at;
        chain.velocities[link] = glm::vec3(0.0f);
    }
}

struct BallNow {
    glm::vec3 middle;
    float scale;
};

void Step(Hair::Chain& chain, const Placed& before, const Placed& holder, std::span<const BallNow> balls,
          std::optional<float> floor, float seconds) {
    const float kept = std::exp(-kDrag * seconds);
    const float own = std::exp(-kRubsItself * seconds);
    glm::quat frame = holder.rotation;
    const glm::quat turned = holder.rotation * glm::inverse(before.rotation);
    for (glm::vec3& point : chain.points) {
        point = glm::mix(point, holder.position + (turned * (point - before.position)), kCarried);
    }
    const glm::vec3 root = holder.position + (holder.rotation * (chain.offsets[0] * holder.scale));
    chain.velocities[0] = (root - chain.points[0]) / seconds;
    chain.points[0] = root;
    for (std::size_t link = 1; link < chain.nodes.size(); ++link) {
        const glm::vec3 from = chain.points[link];
        const glm::vec3& above = chain.points[link - 1];
        glm::vec3& velocity = chain.velocities[link];
        velocity = glm::mix(chain.velocities[link - 1], velocity + (kGravity * seconds), own) * kept;
        glm::vec3 point = from + (velocity * seconds);

        const glm::vec3 rest = frame * (chain.offsets[link] * holder.scale);
        const float length = glm::length(rest);
        const float pull = kStiffness[std::min(link - 1, kStiffness.size() - 1)];
        point = glm::mix(point, above + rest, 1.0f - std::pow(1.0f - pull, seconds * 60.0f));
        const auto keepLength = [&] { point = above + (Unit(point - above, rest / length) * length); };
        const float most = kMostBend[std::min(link - 1, kMostBend.size() - 1)];
        const auto keepBend = [&] {
            point = above + (Within(Unit(point - above, rest / length), rest / length, most) * length);
        };
        keepBend();
        bool touches = false;
        bool floored = false;
        for (std::size_t ball = 0; ball < balls.size(); ++ball) {
            const float reach = chain.reaches[link][ball] * balls[ball].scale;
            const glm::vec3 out = point - balls[ball].middle;
            if (glm::dot(out, out) < reach * reach) {
                point = balls[ball].middle + (Unit(out, glm::vec3(0.0f, 1.0f, 0.0f)) * reach);
                touches = true;
            }
        }
        if (floor.has_value() && point.y < *floor + kGap) {
            point.y = *floor + kGap;
            touches = true;
            floored = true;
        }
        if (touches) {
            point = glm::mix(point, from, kRub);
            keepLength();
        }
        if (touches && !floored) {
            keepBend();
        }
        velocity = (point - from) / seconds;
        if (const float speed = glm::length(velocity); speed > kFastest) {
            velocity *= kFastest / speed;
        }
        chain.points[link] = point;
        frame = glm::normalize(Onto(rest / length, Unit(point - above, rest / length)) * frame);
    }
}

// Turns each bone at the one after it.
void Turn(ecs::World& world, const Hair::Chain& chain, const Placed& holder) {
    glm::quat above = holder.rotation;
    for (std::size_t link = 0; link + 1 < chain.nodes.size(); ++link) {
        const glm::vec3 rest = glm::normalize(above * chain.offsets[link + 1]);
        const glm::quat frame =
            glm::normalize(Onto(rest, Unit(chain.points[link + 1] - chain.points[link], rest)) * above);
        if (auto* local = world.TryGet<ecs::LocalTransform>(chain.nodes[link])) {
            local->translation = chain.offsets[link];
            local->rotation = glm::normalize(glm::inverse(above) * frame);
        }
        above = frame;
    }
}

bool Moved(std::span<const glm::mat4> before, std::span<const glm::mat4> now) {
    for (std::size_t holder = 0; holder < now.size(); ++holder) {
        for (glm::length_t column = 0; column < 4; ++column) {
            if (glm::any(glm::greaterThan(glm::abs(before[holder][column] - now[holder][column]), glm::vec4(1e-5f)))) {
                return true;
            }
        }
    }
    return false;
}

void MoveOne(ecs::World& world, Hair& hair, float delta, const animation::GroundProbe& probe) {
    std::vector<glm::mat4> now;
    now.reserve(hair.holders.size());
    for (const ecs::Entity holder : hair.holders) {
        now.push_back(WorldOf(world, holder));
    }
    const bool moved = hair.placed.empty() || Moved(hair.placed, now);
    if (!moved && hair.still >= kStillFor) {
        return;
    }
    const bool elsewhere =
        hair.placed.empty() || glm::distance(glm::vec3(hair.placed[0][3]), glm::vec3(now[0][3])) > kPutElsewhere;
    if (elsewhere) {
        hair.placed = now;
        for (Hair::Chain& chain : hair.chains) {
            Rest(chain, Between(now[chain.holder], now[chain.holder], 1.0f));
        }
    }
    std::optional<float> floor;
    if (probe) {
        const glm::vec3 head(now[hair.chains.front().holder][3]);
        if (const std::optional<animation::Ground> ground = probe(head + glm::vec3(0.0f, 0.3f, 0.0f), kFloorWithin)) {
            floor = ground->height;
        }
    }
    const int steps =
        elsewhere ? kSettles : std::clamp(static_cast<int>(std::ceil((delta / kStep) - 0.01f)), 1, kMostSteps);
    const float seconds = elsewhere ? kStep : std::min(delta, kStep * kMostSteps) / static_cast<float>(steps);
    std::vector<BallNow> balls(hair.balls.size());
    for (int step = 1; step <= steps; ++step) {
        const float share = static_cast<float>(step) / static_cast<float>(steps);
        for (std::size_t ball = 0; ball < balls.size(); ++ball) {
            const Placed holder = Between(hair.placed[hair.balls[ball].holder], now[hair.balls[ball].holder], share);
            balls[ball] = {holder.position + (holder.rotation * (hair.balls[ball].middle * holder.scale)),
                           holder.scale};
        }
        for (Hair::Chain& chain : hair.chains) {
            const glm::mat4& from = hair.placed[chain.holder];
            const glm::mat4& to = now[chain.holder];
            Step(chain, Between(from, to, share - (1.0f / static_cast<float>(steps))), Between(from, to, share), balls,
                 floor, seconds);
        }
    }
    float fastest = 0.0f;
    for (const Hair::Chain& chain : hair.chains) {
        Turn(world, chain, Between(now[chain.holder], now[chain.holder], 1.0f));
        for (const glm::vec3& velocity : chain.velocities) {
            fastest = std::max(fastest, glm::length(velocity));
        }
    }
    hair.still = moved || fastest > kStillSpeed ? 0.0f : hair.still + delta;
    hair.placed = std::move(now);
}

} // namespace

void AddHair(ecs::World& world, ecs::Entity model, std::span<const ecs::Entity> nodes) {
    Hair hair;
    std::unordered_map<ecs::Entity, std::size_t> chainOf;
    const auto holderOf = [&](ecs::Entity node) {
        const auto found = std::ranges::find(hair.holders, node);
        if (found == hair.holders.end()) {
            hair.holders.push_back(node);
            return hair.holders.size() - 1;
        }
        return static_cast<std::size_t>(found - hair.holders.begin());
    };
    for (const ecs::Entity node : nodes) {
        const NodeName* named = world.TryGet<NodeName>(node);
        const auto* local = world.TryGet<ecs::LocalTransform>(node);
        if (named == nullptr || local == nullptr || !named->value.starts_with(kHairNode)) {
            continue;
        }
        const ecs::Entity above = world.Parent(node);
        if (named->value.starts_with(kHairBall)) {
            hair.balls.push_back({.holder = holderOf(above), .middle = local->translation, .radius = local->scale.x});
            continue;
        }
        // Under a node of a chain it goes on; under any other it begins one.
        const auto found = chainOf.find(above);
        const std::size_t chain = found != chainOf.end() ? found->second : hair.chains.size();
        if (found == chainOf.end()) {
            hair.chains.emplace_back().holder = holderOf(above);
        }
        chainOf.emplace(node, chain);
        Hair::Chain& longer = hair.chains[chain];
        longer.nodes.push_back(node);
        longer.offsets.push_back(local->translation);
    }
    std::erase_if(hair.chains, [](const Hair::Chain& chain) {
        return chain.nodes.size() < 2 || std::any_of(
                                             chain.offsets.begin() + 1, chain.offsets.end(),
                                             [](const glm::vec3& offset) { return glm::length(offset) < 1e-4f; });
    });
    if (hair.chains.empty()) {
        return;
    }
    std::vector<glm::mat4> rest;
    for (const ecs::Entity holder : hair.holders) {
        rest.push_back(WorldOf(world, holder));
    }
    for (Hair::Chain& chain : hair.chains) {
        chain.points.resize(chain.nodes.size());
        chain.velocities.resize(chain.nodes.size());
        Rest(chain, Between(rest[chain.holder], rest[chain.holder], 1.0f));
        for (const glm::vec3& point : chain.points) {
            std::vector<float>& reaches = chain.reaches.emplace_back();
            for (const Hair::Ball& ball : hair.balls) {
                const Placed holder = Between(rest[ball.holder], rest[ball.holder], 1.0f);
                const glm::vec3 middle = holder.position + (holder.rotation * (ball.middle * holder.scale));
                reaches.push_back(std::min(ball.radius + kGap, glm::distance(point, middle) / holder.scale));
            }
        }
    }
    world.Add<Hair>(model, std::move(hair));
}

void KeepHairOfHead(ecs::World& world, ecs::Entity model) {
    if (Hair* hair = world.TryGet<Hair>(model)) {
        const std::size_t head = hair->chains.front().holder;
        for (Hair::Chain& chain : hair->chains) {
            for (std::vector<float>& reaches : chain.reaches) {
                for (std::size_t ball = 0; ball < hair->balls.size(); ++ball) {
                    reaches[ball] = hair->balls[ball].holder == head ? reaches[ball] : 0.0f;
                }
            }
        }
    }
}

void MoveHair(ecs::World& world, float delta, const animation::GroundProbe& probe) {
    DAI_PROFILE_SCOPE("scene::MoveHair");
    if (delta <= 0.0f) {
        return;
    }
    world.Each<Hair>([&](ecs::Entity, Hair& hair) { MoveOne(world, hair, delta, probe); });
}

} // namespace daidalos::scene
