// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/navigation/NavMesh.hpp>

#include <DetourNavMesh.h>
#include <DetourNavMeshQuery.h>
#include <Recast.h>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace daidalos::navigation {

// Polygon flags: walkable, shut by a door, and from kFirstWay on, one for each way off the mesh; and under something
// that gives.
inline constexpr unsigned short kWalk = 1;
inline constexpr unsigned short kShut = 2;
inline constexpr unsigned short kFirstWay = 4;
inline constexpr unsigned short kGives = 1U << 15U;

/// The flags of the polygons that a body which can take these ways goes over.
[[nodiscard]] constexpr unsigned short FlagsOf(NavWays ways) {
    return static_cast<unsigned short>(kWalk | (ways * kFirstWay));
}

struct NavMesh::Impl {
    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl() {
        dtFreeNavMeshQuery(query);
        dtFreeNavMesh(mesh);
    }

    struct FreeCompact {
        void operator()(rcCompactHeightfield* field) const { rcFreeCompactHeightfield(field); }
    };
    /// A tile as the level left it, before what stands in its way: what it is built again from.
    struct Tile {
        std::unique_ptr<rcCompactHeightfield, FreeCompact> field;
        std::vector<unsigned char> areas;
        bool changed = false;
    };

    [[nodiscard]] Tile& TileAt(int x, int y) {
        return tiles[(static_cast<std::size_t>(y) * static_cast<std::size_t>(across)) + static_cast<std::size_t>(x)];
    }
    /// What the tile's part of the level's triangles leaves to walk on.
    [[nodiscard]] core::Result<void> Voxelize(int x, int y, const std::vector<float>& vertices,
                                              const std::vector<int>& triangles, std::span<const NavBox> doors);
    /// Makes the tile's polygons, round the obstacles, in place of those it has.
    [[nodiscard]] core::Result<void> BuildTile(int x, int y);
    /// Shuts or opens a tile's door polygons in a box.
    void Block(const dtMeshTile& tile, const NavBox& box, bool blocked);
    /// Marks the tiles an obstacle is in.
    void Touch(const NavObstacle& obstacle);
    /// Where a body goes that can take these ways, and what they cost it.
    [[nodiscard]] static dtQueryFilter FilterFor(NavWays ways);
    [[nodiscard]] std::vector<glm::vec3> FindPath(const glm::vec3& from, const glm::vec3& to,
                                                  const dtQueryFilter& by) const;

    dtNavMesh* mesh = nullptr;
    dtNavMeshQuery* query = nullptr;
    dtQueryFilter filter;
    /// The same, and never through what gives: what is seen to be clear ahead.
    dtQueryFilter roundAll;
    /// The same, through the shut doors too.
    dtQueryFilter throughDoors;

    NavConfig config;
    /// The settings of every tile; their bounds are the whole level's.
    rcConfig recast{};
    int across = 0;
    int along = 0;
    std::vector<Tile> tiles;
    std::vector<NavLink> links;
    std::vector<NavBox> shut;
    std::map<NavObstacleId, NavObstacle> obstacles;
    NavObstacleId lastObstacle = 0;

    double seconds = 0.0;
    /// One more each time a door is shut or opened, or a tile built again: ways found before may not be the best any
    /// more.
    std::uint32_t changes = 0;
};

} // namespace daidalos::navigation
