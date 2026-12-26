// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace daidalos::navigation {

/// Who walks the mesh, and how fine the mesh is (ADR-0069). Meters and degrees.
struct NavConfig {
    /// The voxels the geometry is cut into, across and up. A quarter of the walker's radius, which is rounded up to
    /// whole ones: with cells of 0.2 m nothing was left of a doorway of 1.1 m, and nobody could go through (ADR-0209).
    float cellSize = 0.08f;
    float cellHeight = 0.1f;
    /// The walker: how tall, how wide, how high a step it climbs, how steep a slope it walks.
    /// A little narrower than the bodies of 0.35 m, which slide along what they graze: a chair in a corridor leaves
    /// room to pass, as it does for a player.
    float agentHeight = 1.8f;
    float agentRadius = 0.3f;
    float agentClimb = 0.45f;
    float maxSlope = 45.0f;
    /// The mesh is made of square tiles this wide, in metres: what changes builds again only those it is in (ADR-0224).
    float tileSize = 8.0f;
};

/// A box in world space: a door's, which the mesh cuts its polygons at, so that it can shut them.
struct NavBox {
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};
};

/// The ways off the mesh (ADR-0224): what one does to get from a point of it to another.
enum class NavWay : std::uint8_t {
    Ladder, // Climbed.
    Window, // Climbed through, over its sill.
    Drop,   // Let oneself fall from a floor to one under it.
    Crawl,  // On hands and knees: a vent, a hole at the foot of a wall.
};
inline constexpr std::size_t kNavWays = 4;

/// Which ways a body can take, a bit each: a dog climbs no ladder.
using NavWays = std::uint8_t;
[[nodiscard]] constexpr NavWays WayBit(NavWay way) {
    return static_cast<NavWays>(1U << static_cast<unsigned>(way));
}
inline constexpr NavWays kNoWays = 0;
inline constexpr NavWays kEveryWay = (1U << kNavWays) - 1U;

/// A way off the mesh, from one point on it to another.
struct NavLink {
    glm::vec3 from{0.0f};
    glm::vec3 to{0.0f};
    NavWay way = NavWay::Ladder;
    /// Whether it is taken from its end too.
    bool both = true;
};

/// Something that stands in the way: the outline of its footprint, seen from above, and the heights it is between.
struct NavObstacle {
    std::vector<glm::vec2> outline;
    float low = 0.0f;
    float high = 0.0f;
    /// Whether whoever has no other way pushes it aside, as a door's open leaf (ADR-0225): walkers go round it if that
    /// is not much longer, and up to it if nothing leads round.
    bool gives = false;
    /// Around the corners of a box, however it lies, or of anything else.
    [[nodiscard]] static NavObstacle Around(std::span<const glm::vec3> corners);
};
/// One that a mesh has: 0 is none.
using NavObstacleId = std::uint32_t;

/// Where walkers can go, and the ways between two points (ADR-0069): Recast builds it from the level's
/// triangles, and Detour finds paths on it. Doors block the polygons they stand on while they are shut.
class NavMesh {
public:
    /// From triangles in world space, three indices each, and the boxes of the doors, whose polygons stay
    /// apart for SetBlocked.
    [[nodiscard]] static core::Result<NavMesh> Build(std::span<const glm::vec3> positions,
                                                     std::span<const std::uint32_t> indices,
                                                     std::span<const NavBox> doors = {}, const NavConfig& config = {},
                                                     std::span<const NavLink> links = {});

    NavMesh(NavMesh&& other) noexcept;
    NavMesh& operator=(NavMesh&& other) noexcept;
    NavMesh(const NavMesh&) = delete;
    NavMesh& operator=(const NavMesh&) = delete;
    ~NavMesh();

    /// The corners of the shortest way from one point to another, the first being the start and the last the
    /// end, or the nearest reachable point to it. Empty when either is off the mesh. By the links too that are among
    /// the ways given.
    [[nodiscard]] std::vector<glm::vec3> FindPath(const glm::vec3& from, const glm::vec3& to,
                                                  NavWays ways = kNoWays) const;
    /// The same as if every door were open: where a sound goes, muffled by those that are not (ADR-0211).
    [[nodiscard]] std::vector<glm::vec3> FindPathThroughDoors(const glm::vec3& from, const glm::vec3& to) const;
    /// The nearest point of the mesh where a walker may stand, within a reach across and up: under nothing that gives.
    [[nodiscard]] std::optional<glm::vec3> NearestPoint(const glm::vec3& point,
                                                        const glm::vec3& reach = {2.0f, 4.0f, 2.0f}) const;
    /// Shuts or opens the door polygons whose centers are in a box: a door given to Build, closed or open.
    void SetBlocked(const glm::vec3& low, const glm::vec3& high, bool blocked);

    /// Puts something in the way, moves it, or takes it away. The walkers go round it once Rebuild has gone over the
    /// tiles it is in; what is no higher than a step is walked over.
    [[nodiscard]] NavObstacleId AddObstacle(const NavObstacle& obstacle);
    void MoveObstacle(NavObstacleId id, const NavObstacle& obstacle);
    void RemoveObstacle(NavObstacleId id);
    /// Builds again at most so many of the tiles that changed; returns how many are left.
    std::size_t Rebuild(std::size_t most = 1);

    /// The links given to Build that have both ends on the mesh, by their places in that list.
    [[nodiscard]] std::vector<std::uint32_t> JoinedLinks() const;

    [[nodiscard]] std::size_t PolygonCount() const;
    /// The edges of every polygon, as pairs of points, for an editor to draw the mesh (ADR-0106).
    [[nodiscard]] std::vector<glm::vec3> Edges() const;
    /// Seconds the build took.
    [[nodiscard]] double BuildSeconds() const;

private:
    friend class Crowd; // Which walks on it.
    struct Impl;
    explicit NavMesh(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

} // namespace daidalos::navigation
