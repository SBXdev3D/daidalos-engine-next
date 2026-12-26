// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/scene/Ladders.hpp>
#include <daidalos/scene/Links.hpp>
#include <daidalos/scene/Movers.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace daidalos::scene {

namespace {

using navigation::NavWay;

constexpr float kGravity = 9.81f;
// A drop's edge: past the rail one climbs over, or where the floor ends, this share of the way across; the rail itself
// is not further than so many metres.
constexpr float kEdge = 0.55f;
constexpr float kPastRail = 0.75f;
// Past a rail there is no floor: it falls this share of the way through a climb, before its feet are down.
constexpr float kFallsAt = 0.68f;
// The shares of a climb over a sill between which the body is lifted for one that is not the clip's.
constexpr float kLiftedFrom = 0.15f;
constexpr float kLiftedBy = 0.35f;
constexpr float kLowersFrom = 0.65f;
constexpr float kLowersBy = 0.85f;

// A blocker lies still after so many seconds in which it moved no more than this on a step.
constexpr float kStillFor = 0.4f;
constexpr float kStillMoves = 0.002f;
constexpr float kStillTurns = 0.002f;
// Moved this much, or turned by this, it is put in the mesh anew; carried this far from there, it is taken out.
constexpr float kPutAgain = 0.05f;
constexpr float kPutTurned = 0.05f;
constexpr float kGone = 0.4f;

/// Radians between two rotations.
float TurnedBy(const glm::quat& one, const glm::quat& other) {
    return 2.0f * std::acos(std::min(std::abs(glm::dot(one, other)), 1.0f));
}

glm::vec3 LevelDirection(const glm::vec3& from, const glm::vec3& to, const glm::vec3& otherwise) {
    const glm::vec3 flat(to.x - from.x, 0.0f, to.z - from.z);
    const float length = glm::length(flat);
    return length > 1e-3f ? flat / length : otherwise;
}

} // namespace

std::string_view LinkWayName(NavWay way) {
    switch (way) {
    case NavWay::Window:
        return "window";
    case NavWay::Drop:
        return "drop";
    case NavWay::Crawl:
        return "crawl";
    case NavWay::Ladder:
        break;
    }
    return {};
}

std::optional<NavWay> LinkWayOf(std::string_view name) {
    for (const NavWay way : {NavWay::Window, NavWay::Drop, NavWay::Crawl}) {
        if (name == LinkWayName(way)) {
            return way;
        }
    }
    return std::nullopt;
}

std::vector<WayOff> WaysOff(ecs::World& world) {
    std::vector<WayOff> ways;
    world.Each<Link>([&](ecs::Entity entity, const Link& link) {
        const glm::mat4 matrix = math::ToMatrix(WorldPose(world, entity));
        ways.push_back({.entity = entity,
                        .link = {.from = glm::vec3(matrix[3]),
                                 .to = math::TransformPoint(matrix, link.to),
                                 .way = link.way,
                                 .both = link.both && link.way != NavWay::Drop},
                        .sill = link.sill * glm::length(glm::vec3(matrix[1]))});
    });
    world.Each<Ladder>([&](ecs::Entity entity, const Ladder& ladder) {
        if (!ladder.floor.has_value()) {
            return;
        }
        const animation::LadderLine line = LadderInWorld(ladder, math::ToMatrix(WorldPose(world, entity)));
        // A grown body's own lengths, as LadderInReach's.
        const animation::Climb climb(line, {}, animation::Climb::End::Bottom, {line.foot, -line.toward});
        ways.push_back({.entity = entity,
                        .link = {.from = climb.StandingAt(animation::Climb::End::Bottom).feet,
                                 .to = climb.StandingAt(animation::Climb::End::Top).feet,
                                 .way = NavWay::Ladder}});
    });
    return ways;
}

std::vector<navigation::NavLink> NavLinksOf(const std::vector<WayOff>& ways) {
    std::vector<navigation::NavLink> links;
    links.reserve(ways.size());
    for (const WayOff& way : ways) {
        links.push_back(way.link);
    }
    return links;
}

Crossing::Crossing(const WayOff& way, bool backwards, const animation::Standing& standing, const CrossingPace& pace)
    : m_faced(standing.facing), m_sill(way.sill) {
    const glm::vec3 start = backwards ? way.link.to : way.link.from;
    const glm::vec3 end = backwards ? way.link.from : way.link.to;
    m_ahead = LevelDirection(start, end, standing.facing);
    const auto walk = [&pace](const glm::vec3& from, const glm::vec3& to) {
        return std::max(glm::distance(from, to) / std::max(pace.walks, 0.1f), 0.25f);
    };
    m_stages.push_back({CrossingStep::Nears, walk(standing.feet, start), standing.feet, start});
    switch (way.link.way) {
    case NavWay::Window:
        Add(CrossingStep::Over, pace.over, end);
        break;
    case NavWay::Drop: {
        // Over the rail, or to where the floor ends, and down from there as anything falls.
        const float across = glm::length(glm::vec2(end.x - start.x, end.z - start.z));
        const bool rail = m_sill > 0.0f;
        const glm::vec3 edge = start + (m_ahead * (rail ? std::min(across * 0.8f, kPastRail) : across * kEdge));
        Add(rail ? CrossingStep::Over : CrossingStep::Nears, rail ? pace.over * kFallsAt : walk(start, edge), edge);
        Add(CrossingStep::Falls, std::sqrt(2.0f * std::max(edge.y - end.y, 0.01f) / kGravity), end);
        Add(CrossingStep::Lands, pace.lands, end);
        break;
    }
    case NavWay::Crawl:
        Add(CrossingStep::Lowers, pace.lowers, start);
        Add(CrossingStep::Crawls, glm::distance(start, end) / std::max(pace.crawls, 0.05f), end);
        Add(CrossingStep::Rises, pace.rises, end);
        break;
    case NavWay::Ladder:
        break; // A Climb's.
    }
}

void Crossing::Add(CrossingStep step, float seconds, const glm::vec3& to) {
    m_stages.push_back({step, std::max(seconds, 1e-3f), m_stages.back().to, to});
}

void Crossing::Advance(float delta) {
    m_began = false;
    m_time += delta;
    while (m_next < m_stages.size() && m_time >= m_stages[m_next].seconds) {
        m_time -= m_stages[m_next].seconds;
        ++m_next;
        m_began = true;
    }
}

float Crossing::Share() const {
    return m_next < m_stages.size() ? std::clamp(m_time / m_stages[m_next].seconds, 0.0f, 1.0f) : 1.0f;
}

float Crossing::Fall() const {
    const auto falls = std::ranges::find(m_stages, CrossingStep::Falls, &Stage::step);
    return falls != m_stages.end() ? falls->from.y - falls->to.y : 0.0f;
}

animation::Standing Crossing::Place() const {
    if (m_next >= m_stages.size()) {
        return {To(), m_ahead};
    }
    const Stage& stage = m_stages[m_next];
    const float share = Share();
    glm::vec3 feet = glm::mix(stage.from, stage.to, share);
    if (stage.step == CrossingStep::Falls) {
        feet.y = stage.from.y + ((stage.to.y - stage.from.y) * share * share);
    } else if (stage.step == CrossingStep::Over) {
        const float lifted =
            glm::smoothstep(kLiftedFrom, kLiftedBy, share) * (1.0f - glm::smoothstep(kLowersFrom, kLowersBy, share));
        feet.y += (m_sill - kClipSill) * lifted;
    }
    glm::vec3 facing = m_ahead;
    if (m_next == 0) {
        const float turned = std::atan2(m_faced.x * m_ahead.z - m_faced.z * m_ahead.x, glm::dot(m_faced, m_ahead));
        facing = glm::angleAxis(-turned * glm::smoothstep(0.0f, 1.0f, share), math::kUp) * m_faced;
    }
    return {feet, facing};
}

bool IsTaken(ecs::World& world, ecs::Entity link, ecs::Entity but) {
    bool taken = false;
    world.Each<Climber>([&](ecs::Entity entity, const Climber& climber) {
        taken = taken || (climber.ladder == link && entity != but);
    });
    world.Each<Crosser>(
        [&](ecs::Entity entity, const Crosser& crosser) { taken = taken || (crosser.link == link && entity != but); });
    return taken;
}

void UpdateBlockers(ecs::World& world, const physics::PhysicsWorld& physics, navigation::NavMesh& mesh, float step) {
    world.Each<Blocker, RigidBody>([&](ecs::Entity /*entity*/, Blocker& blocker, const RigidBody& body) {
        const glm::vec3 at = physics.BodyPosition(body.body);
        const glm::quat turn = physics.BodyRotation(body.body);
        const bool moves = glm::distance(at, blocker.at) > kStillMoves || TurnedBy(turn, blocker.turn) > kStillTurns;
        blocker.still = moves ? 0.0f : blocker.still + step;
        blocker.at = at;
        blocker.turn = turn;
        const float off = glm::distance(at, blocker.putAt);
        if (blocker.id != 0 && off > kGone) {
            mesh.RemoveObstacle(blocker.id);
            blocker.id = 0;
        }
        if (blocker.still < kStillFor ||
            (blocker.id != 0 && off < kPutAgain && TurnedBy(turn, blocker.putTurn) < kPutTurned)) {
            return;
        }
        std::array<glm::vec3, 8> corners{};
        for (std::size_t corner = 0; corner < corners.size(); ++corner) {
            const glm::vec3 local((corner & 1) != 0 ? blocker.high.x : blocker.low.x,
                                  (corner & 2) != 0 ? blocker.high.y : blocker.low.y,
                                  (corner & 4) != 0 ? blocker.high.z : blocker.low.z);
            corners[corner] = at + (turn * local);
        }
        const navigation::NavObstacle obstacle = navigation::NavObstacle::Around(corners);
        if (blocker.id == 0) {
            blocker.id = mesh.AddObstacle(obstacle);
        } else {
            mesh.MoveObstacle(blocker.id, obstacle);
        }
        blocker.putAt = at;
        blocker.putTurn = turn;
    });
}

} // namespace daidalos::scene
