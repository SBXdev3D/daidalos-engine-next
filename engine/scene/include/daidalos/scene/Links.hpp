// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/navigation/Crowd.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// The ways off the navigation mesh that a level places, who takes them, and what gets in the way of those who walk on
// it (ADR-0224).
namespace daidalos::scene {

/// A link's kind, as a level file says it. A ladder is none: it is a component of its own.
[[nodiscard]] std::string_view LinkWayName(navigation::NavWay way);
[[nodiscard]] std::optional<navigation::NavWay> LinkWayOf(std::string_view name);

/// A way off the mesh where it is in the world.
struct WayOff {
    /// The entity with the Link or the Ladder.
    ecs::Entity entity;
    navigation::NavLink link;
    float sill = 0.0f;
};
/// All those of a level: its links, and its ladders with a floor at their top. What NavMesh::Build is given, by way of
/// NavLinksOf, and what a CrowdCrossing's number is a place in.
[[nodiscard]] std::vector<WayOff> WaysOff(ecs::World& world);
[[nodiscard]] std::vector<navigation::NavLink> NavLinksOf(const std::vector<WayOff>& ways);

/// What a body does, one after another, on a link that is no ladder. The game plays a clip for each.
enum class CrossingStep : std::uint8_t {
    Nears,  // Walks the last of the way to where the link starts.
    Over,   // Climbs over the sill or the rail.
    Falls,  // Goes down through the air.
    Lands,  // Takes the fall in its legs.
    Lowers, // Goes down on its hands.
    Crawls,
    Rises, // Gets up.
    Done,
};

/// How long each takes a body, in seconds, and how fast it crawls, in metres a second.
struct CrossingPace {
    float walks = 1.0f;
    float over = 2.4f;
    float lands = 1.2f;
    float lowers = 1.0f;
    float crawls = 0.45f;
    float rises = 2.0f;
};

/// One body's way over a link that is no ladder: where it is at each moment. It is placed there, not swept.
class Crossing {
public:
    Crossing(const WayOff& way, bool backwards, const animation::Standing& standing, const CrossingPace& pace = {});

    void Advance(float delta);
    [[nodiscard]] CrossingStep Step() const {
        return m_next < m_stages.size() ? m_stages[m_next].step : CrossingStep::Done;
    }
    /// Whether the step began on the last Advance.
    [[nodiscard]] bool Began() const { return m_began; }
    /// From 0 to 1, how far through its step it is.
    [[nodiscard]] float Share() const;
    [[nodiscard]] animation::Standing Place() const;
    /// Where it stood before, and where it will.
    [[nodiscard]] const glm::vec3& From() const { return m_stages.front().from; }
    [[nodiscard]] const glm::vec3& To() const { return m_stages.back().to; }
    /// Metres it falls.
    [[nodiscard]] float Fall() const;

private:
    struct Stage {
        CrossingStep step = CrossingStep::Nears;
        float seconds = 1.0f;
        glm::vec3 from{0.0f};
        glm::vec3 to{0.0f};
    };
    void Add(CrossingStep step, float seconds, const glm::vec3& to);

    std::vector<Stage> m_stages;
    std::size_t m_next = 0;
    float m_time = 0.0f;
    bool m_began = true;
    glm::vec3 m_faced{0.0f, 0.0f, -1.0f};
    glm::vec3 m_ahead{0.0f, 0.0f, -1.0f};
    float m_sill = 0.0f;
};

/// The height of the sill that a clip which climbs over one is made for: the body is lifted over a higher one.
inline constexpr float kClipSill = 0.9f;

/// ECS component on a body that takes a link which is no ladder (who takes a ladder has a Climber).
struct Crosser {
    ecs::Entity link;
    Crossing crossing;
};
/// Whether anyone but this body is on a link or a ladder: they take it one at a time.
[[nodiscard]] bool IsTaken(ecs::World& world, ecs::Entity link, ecs::Entity but);

/// ECS component on a loose object that Body::blocks: its box in its own frame, and what the navigation mesh has of it.
struct Blocker {
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};
    navigation::NavObstacleId id = 0;
    /// Where it was a step ago, how long it has not moved, and where it was when it was put in the mesh.
    glm::vec3 at{0.0f};
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    float still = 0.0f;
    glm::vec3 putAt{0.0f};
    glm::quat putTurn{1.0f, 0.0f, 0.0f, 0.0f};
};
/// Puts each blocker in the mesh once it lies still, and takes it out when it is moved away. The scene does so on every
/// fixed step, after the physics, and builds again a tile that changed.
void UpdateBlockers(ecs::World& world, const physics::PhysicsWorld& physics, navigation::NavMesh& mesh, float step);

} // namespace daidalos::scene
