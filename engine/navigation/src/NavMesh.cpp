// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/navigation/NavMesh.hpp>

#include <glm/common.hpp>
#include <glm/vector_relational.hpp>

#include <DetourNavMeshBuilder.h>
#include <Recast.h>
#include <RecastAlloc.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <format>
#include <ranges>

#include "NavMeshImpl.hpp"

namespace daidalos::navigation {

namespace {

constexpr std::string_view kModule = "navigation";
constexpr int kMaxPolys = 1024;
// The areas of the polygons: a door's, from kFirstWayArea on, one for each way off the mesh, and what gives.
constexpr unsigned char kDoorArea = 2;
constexpr unsigned char kFirstWayArea = 3;
// How much longer than a walk a metre of each takes, by NavWay: what a way round may cost before it is the shorter.
constexpr std::array<float, kNavWays> kWayCosts{4.0f, 3.0f, 1.5f, 3.0f};
constexpr unsigned char kGivesArea = kFirstWayArea + kNavWays;
constexpr float kGivesCost = 15.0f;
// How near the mesh a link's end must be, across.
constexpr float kLinkReach = 0.6f;
constexpr int kMaxNodes = 4096;

core::Error Fail(const std::string& message) {
    return core::Error{core::ErrorCode::InvalidArgument, kModule, message};
}

/// Whether an outline goes round from +X to +Z.
bool GoesRight(std::span<const glm::vec2> outline) {
    float area = 0.0f;
    for (std::size_t index = 0; index < outline.size(); ++index) {
        const glm::vec2& one = outline[index];
        const glm::vec2& next = outline[(index + 1) % outline.size()];
        area += (one.x * next.y) - (one.y * next.x);
    }
    return area > 0.0f;
}

// Frees what Recast allocates.
struct Heightfield {
    rcHeightfield* value = rcAllocHeightfield();
    ~Heightfield() { rcFreeHeightField(value); }
};
struct Contours {
    rcContourSet* value = rcAllocContourSet();
    ~Contours() { rcFreeContourSet(value); }
};
struct PolyMesh {
    rcPolyMesh* value = rcAllocPolyMesh();
    ~PolyMesh() { rcFreePolyMesh(value); }
};
struct Detail {
    rcPolyMeshDetail* value = rcAllocPolyMeshDetail();
    ~Detail() { rcFreePolyMeshDetail(value); }
};

} // namespace

NavMesh::NavMesh(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
NavMesh::NavMesh(NavMesh&& other) noexcept = default;
NavMesh& NavMesh::operator=(NavMesh&& other) noexcept = default;
NavMesh::~NavMesh() = default;

core::Result<void> NavMesh::Impl::Voxelize(int x, int y, const std::vector<float>& vertices,
                                           const std::vector<int>& triangles, std::span<const NavBox> doors) {
    Tile& tile = TileAt(x, y);
    if (triangles.empty()) {
        return {};
    }
    rcConfig cfg = recast;
    const float wide = static_cast<float>(cfg.tileSize) * cfg.cs;
    const float border = static_cast<float>(cfg.borderSize) * cfg.cs;
    cfg.bmin[0] = recast.bmin[0] + (static_cast<float>(x) * wide) - border;
    cfg.bmin[2] = recast.bmin[2] + (static_cast<float>(y) * wide) - border;
    cfg.bmax[0] = recast.bmin[0] + (static_cast<float>(x + 1) * wide) + border;
    cfg.bmax[2] = recast.bmin[2] + (static_cast<float>(y + 1) * wide) + border;

    rcContext context(false);
    Heightfield solid;
    if (!rcCreateHeightfield(&context, *solid.value, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) {
        return tl::unexpected(Fail("Cannot make the height field"));
    }
    const int vertexCount = static_cast<int>(vertices.size() / 3);
    const int triangleCount = static_cast<int>(triangles.size() / 3);
    std::vector<unsigned char> areas(static_cast<std::size_t>(triangleCount), 0);
    rcMarkWalkableTriangles(&context, cfg.walkableSlopeAngle, vertices.data(), vertexCount, triangles.data(),
                            triangleCount, areas.data());
    if (!rcRasterizeTriangles(&context, vertices.data(), vertexCount, triangles.data(), areas.data(), triangleCount,
                              *solid.value, cfg.walkableClimb)) {
        return tl::unexpected(Fail("Cannot rasterize the level"));
    }
    rcFilterLowHangingWalkableObstacles(&context, cfg.walkableClimb, *solid.value);
    rcFilterLedgeSpans(&context, cfg.walkableHeight, cfg.walkableClimb, *solid.value);
    rcFilterWalkableLowHeightSpans(&context, cfg.walkableHeight, *solid.value);

    std::unique_ptr<rcCompactHeightfield, FreeCompact> field(rcAllocCompactHeightfield());
    if (!rcBuildCompactHeightfield(&context, cfg.walkableHeight, cfg.walkableClimb, *solid.value, *field) ||
        !rcErodeWalkableArea(&context, cfg.walkableRadius, *field)) {
        return tl::unexpected(Fail("Cannot find the walkable regions"));
    }
    // Doors are an area of their own: their polygons stop at the door's box.
    for (const NavBox& door : doors) {
        rcMarkBoxArea(&context, &door.low.x, &door.high.x, kDoorArea, *field);
    }
    tile.areas.assign(field->areas, field->areas + field->spanCount);
    if (std::ranges::any_of(tile.areas, [](unsigned char area) { return area != RC_NULL_AREA; })) {
        tile.field = std::move(field);
    } else {
        tile.areas.clear();
    }
    return {};
}

core::Result<void> NavMesh::Impl::BuildTile(int x, int y) {
    Tile& tile = TileAt(x, y);
    tile.changed = false;
    if (const dtTileRef old = mesh->getTileRefAt(x, y, 0); old != 0) {
        mesh->removeTile(old, nullptr, nullptr);
    }
    if (tile.field == nullptr) {
        return {};
    }
    rcContext context(false);
    rcCompactHeightfield& field = *tile.field;
    std::ranges::copy(tile.areas, field.areas);
    // The room a body needs is off what stands in its way, as it is off the walls. It goes under what is higher than
    // it, and steps over what is no higher than a step.
    std::vector<float> outline;
    std::vector<float> wider;
    const auto mark = [&](const NavObstacle& obstacle) {
        outline.clear();
        // Recast takes it one way round only, and would narrow the other.
        const auto put = [&outline](const glm::vec2& point) {
            outline.insert(outline.end(), {point.x, 0.0f, point.y});
        };
        if (GoesRight(obstacle.outline)) {
            std::ranges::for_each(obstacle.outline, put);
        } else {
            std::ranges::for_each(std::views::reverse(obstacle.outline), put);
        }
        const int corners = static_cast<int>(obstacle.outline.size());
        wider.assign(outline.size() * 4, 0.0f);
        const int most = static_cast<int>(wider.size() / 3);
        const int count = rcOffsetPoly(outline.data(), corners, config.agentRadius, wider.data(), most);
        if (count > 0) {
            rcMarkConvexPolyArea(&context, wider.data(), count, obstacle.low - config.agentHeight,
                                 obstacle.high - config.agentClimb, obstacle.gives ? kGivesArea : RC_NULL_AREA, field);
        }
    };
    std::ranges::for_each(std::views::values(obstacles), mark);
    Contours contours;
    PolyMesh polygons;
    Detail detail;
    if (!rcBuildDistanceField(&context, field) ||
        !rcBuildRegions(&context, field, recast.borderSize, recast.minRegionArea, recast.mergeRegionArea) ||
        !rcBuildContours(&context, field, recast.maxSimplificationError, recast.maxEdgeLen, *contours.value) ||
        !rcBuildPolyMesh(&context, *contours.value, recast.maxVertsPerPoly, *polygons.value) ||
        !rcBuildPolyMeshDetail(&context, *polygons.value, field, recast.detailSampleDist, recast.detailSampleMaxError,
                               *detail.value)) {
        return tl::unexpected(Fail("Cannot make the polygons"));
    }
    // As large as the rest of the field, and made again each time.
    rcFree(field.dist);
    field.dist = nullptr;
    if (polygons.value->npolys == 0) {
        return {};
    }
    for (int index = 0; index < polygons.value->npolys; ++index) {
        const unsigned char area = polygons.value->areas[index];
        unsigned short& flags = polygons.value->flags[index];
        flags = area == RC_WALKABLE_AREA || area == kDoorArea || area == kGivesArea ? kWalk : 0;
        if (area == kGivesArea) {
            flags |= kGives;
        }
    }

    // Detour keeps the links that start in this tile.
    std::vector<float> ends;
    std::vector<float> reaches;
    std::vector<unsigned short> flags;
    std::vector<unsigned char> areas;
    std::vector<unsigned char> ways;
    std::vector<unsigned int> numbers;
    for (std::size_t index = 0; index < links.size(); ++index) {
        const NavLink& link = links[index];
        const auto way = static_cast<unsigned char>(link.way);
        ends.insert(ends.end(), {link.from.x, link.from.y, link.from.z, link.to.x, link.to.y, link.to.z});
        reaches.push_back(kLinkReach);
        flags.push_back(static_cast<unsigned short>(WayBit(link.way) * kFirstWay));
        areas.push_back(static_cast<unsigned char>(kFirstWayArea + way));
        ways.push_back(link.both ? DT_OFFMESH_CON_BIDIR : 0);
        numbers.push_back(static_cast<unsigned int>(index));
    }

    dtNavMeshCreateParams params{};
    params.verts = polygons.value->verts;
    params.vertCount = polygons.value->nverts;
    params.polys = polygons.value->polys;
    params.polyAreas = polygons.value->areas;
    params.polyFlags = polygons.value->flags;
    params.polyCount = polygons.value->npolys;
    params.nvp = polygons.value->nvp;
    params.detailMeshes = detail.value->meshes;
    params.detailVerts = detail.value->verts;
    params.detailVertsCount = detail.value->nverts;
    params.detailTris = detail.value->tris;
    params.detailTriCount = detail.value->ntris;
    params.offMeshConVerts = ends.data();
    params.offMeshConRad = reaches.data();
    params.offMeshConFlags = flags.data();
    params.offMeshConAreas = areas.data();
    params.offMeshConDir = ways.data();
    params.offMeshConUserID = numbers.data();
    params.offMeshConCount = static_cast<int>(links.size());
    params.walkableHeight = config.agentHeight;
    params.walkableRadius = config.agentRadius;
    params.walkableClimb = config.agentClimb;
    params.tileX = x;
    params.tileY = y;
    rcVcopy(params.bmin, polygons.value->bmin);
    rcVcopy(params.bmax, polygons.value->bmax);
    params.cs = recast.cs;
    params.ch = recast.ch;
    params.buildBvTree = true;
    unsigned char* data = nullptr;
    int size = 0;
    if (!dtCreateNavMeshData(&params, &data, &size)) {
        return tl::unexpected(Fail("Cannot make the navigation data"));
    }
    dtTileRef added = 0;
    if (dtStatusFailed(mesh->addTile(data, size, DT_TILE_FREE_DATA, 0, &added))) {
        dtFree(data);
        return tl::unexpected(Fail("Cannot add a tile to the navigation mesh"));
    }
    for (const NavBox& box : shut) {
        Block(*mesh->getTileByRef(added), box, true);
    }
    return {};
}

core::Result<NavMesh> NavMesh::Build(std::span<const glm::vec3> positions, std::span<const std::uint32_t> indices,
                                     std::span<const NavBox> doors, const NavConfig& config,
                                     std::span<const NavLink> links) {
    DAI_PROFILE_SCOPE("navigation::Build");
    const auto start = std::chrono::steady_clock::now();
    if (positions.empty() || indices.size() < 3) {
        return tl::unexpected(Fail("A navigation mesh needs triangles"));
    }
    auto impl = std::make_unique<Impl>();
    impl->config = config;
    impl->links.assign(links.begin(), links.end());
    rcConfig& cfg = impl->recast;
    cfg.cs = config.cellSize;
    cfg.ch = config.cellHeight;
    cfg.walkableSlopeAngle = config.maxSlope;
    cfg.walkableHeight = static_cast<int>(std::ceil(config.agentHeight / cfg.ch));
    cfg.walkableClimb = static_cast<int>(std::floor(config.agentClimb / cfg.ch));
    cfg.walkableRadius = static_cast<int>(std::ceil(config.agentRadius / cfg.cs));
    cfg.maxEdgeLen = static_cast<int>(12.0f / cfg.cs);
    cfg.maxSimplificationError = 1.3f;
    // Square metres, in cells: an island smaller than the first is no floor, and a region smaller than the second is
    // one with its neighbour.
    constexpr float kLeastRegion = 2.56f;
    constexpr float kMergedRegion = 16.0f;
    cfg.minRegionArea = static_cast<int>(kLeastRegion / (cfg.cs * cfg.cs));
    cfg.mergeRegionArea = static_cast<int>(kMergedRegion / (cfg.cs * cfg.cs));
    cfg.maxVertsPerPoly = 6;
    cfg.detailSampleDist = cfg.cs * 6.0f;
    cfg.detailSampleMaxError = cfg.ch;
    // Each tile sees a little of those around it, so that its edges are theirs too.
    cfg.tileSize = std::max(static_cast<int>(std::lround(config.tileSize / cfg.cs)), 16);
    cfg.borderSize = cfg.walkableRadius + 3;
    cfg.width = cfg.tileSize + (cfg.borderSize * 2);
    cfg.height = cfg.width;
    rcCalcBounds(&positions.front().x, static_cast<int>(positions.size()), cfg.bmin, cfg.bmax);

    const float wide = static_cast<float>(cfg.tileSize) * cfg.cs;
    const float border = static_cast<float>(cfg.borderSize) * cfg.cs;
    impl->across = std::max(static_cast<int>(std::ceil((cfg.bmax[0] - cfg.bmin[0]) / wide)), 1);
    impl->along = std::max(static_cast<int>(std::ceil((cfg.bmax[2] - cfg.bmin[2]) / wide)), 1);
    const std::size_t count = static_cast<std::size_t>(impl->across) * static_cast<std::size_t>(impl->along);
    // What Detour's references leave for the tiles and for the polygons of one: 22 bits, the rest telling a tile from
    // the one it was before.
    constexpr unsigned kReferenceBits = 22;
    constexpr unsigned kLeastPolygonBits = 10;
    const auto tileBits = static_cast<unsigned>(std::bit_width(count - 1));
    if (tileBits > kReferenceBits - kLeastPolygonBits) {
        return tl::unexpected(Fail(std::format("Too many tiles, {}: make them larger", count)));
    }
    impl->tiles.resize(count);

    // The triangles of each tile, and of the border it sees.
    std::vector<std::vector<int>> triangles(count);
    for (std::size_t first = 0; first + 2 < indices.size(); first += 3) {
        glm::vec3 low = positions[indices[first]];
        glm::vec3 high = low;
        for (std::size_t corner = 1; corner < 3; ++corner) {
            low = glm::min(low, positions[indices[first + corner]]);
            high = glm::max(high, positions[indices[first + corner]]);
        }
        const auto tileOf = [wide](float at, float least, int most) {
            return std::clamp(static_cast<int>(std::floor((at - least) / wide)), 0, most - 1);
        };
        for (int y = tileOf(low.z - border, cfg.bmin[2], impl->along);
             y <= tileOf(high.z + border, cfg.bmin[2], impl->along); ++y) {
            for (int x = tileOf(low.x - border, cfg.bmin[0], impl->across);
                 x <= tileOf(high.x + border, cfg.bmin[0], impl->across); ++x) {
                std::vector<int>& of =
                    triangles[(static_cast<std::size_t>(y) * static_cast<std::size_t>(impl->across)) +
                              static_cast<std::size_t>(x)];
                of.insert(of.end(), {static_cast<int>(indices[first]), static_cast<int>(indices[first + 1]),
                                     static_cast<int>(indices[first + 2])});
            }
        }
    }

    dtNavMeshParams params{};
    rcVcopy(params.orig, cfg.bmin);
    params.tileWidth = wide;
    params.tileHeight = wide;
    params.maxTiles = static_cast<int>(std::bit_ceil(count));
    params.maxPolys = 1 << (kReferenceBits - tileBits);
    impl->mesh = dtAllocNavMesh();
    if (impl->mesh == nullptr || dtStatusFailed(impl->mesh->init(&params))) {
        return tl::unexpected(Fail("Cannot start the navigation mesh"));
    }
    // The vertices, as Recast wants them.
    std::vector<float> vertices;
    vertices.reserve(positions.size() * 3);
    for (const glm::vec3& position : positions) {
        vertices.insert(vertices.end(), {position.x, position.y, position.z});
    }
    for (int y = 0; y < impl->along; ++y) {
        for (int x = 0; x < impl->across; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(impl->across)) + static_cast<std::size_t>(x);
            DAI_TRY(impl->Voxelize(x, y, vertices, triangles[index], doors));
            DAI_TRY(impl->BuildTile(x, y));
        }
    }
    impl->query = dtAllocNavMeshQuery();
    if (impl->query == nullptr || dtStatusFailed(impl->query->init(impl->mesh, kMaxNodes))) {
        return tl::unexpected(Fail("Cannot start the path queries"));
    }
    impl->filter = Impl::FilterFor(kNoWays);
    impl->roundAll = impl->filter;
    impl->roundAll.setExcludeFlags(kShut | kGives);
    impl->throughDoors.setIncludeFlags(kWalk);
    impl->throughDoors.setExcludeFlags(0);
    impl->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    NavMesh mesh(std::move(impl));
    if (mesh.PolygonCount() == 0) {
        return tl::unexpected(Fail("Nothing to walk on"));
    }
    return mesh;
}

dtQueryFilter NavMesh::Impl::FilterFor(NavWays ways) {
    dtQueryFilter able;
    able.setIncludeFlags(FlagsOf(ways));
    able.setExcludeFlags(kShut);
    able.setAreaCost(kGivesArea, kGivesCost);
    for (std::size_t way = 0; way < kNavWays; ++way) {
        able.setAreaCost(static_cast<int>(kFirstWayArea + way), kWayCosts[way]);
    }
    return able;
}

std::vector<glm::vec3> NavMesh::Impl::FindPath(const glm::vec3& from, const glm::vec3& to,
                                               const dtQueryFilter& by) const {
    constexpr std::array<float, 3> kReach{2.0f, 4.0f, 2.0f};
    dtPolyRef start = 0;
    dtPolyRef end = 0;
    std::array<float, 3> startPoint{};
    std::array<float, 3> endPoint{};
    query->findNearestPoly(&from.x, kReach.data(), &by, &start, startPoint.data());
    query->findNearestPoly(&to.x, kReach.data(), &by, &end, endPoint.data());
    if (start == 0 || end == 0) {
        return {};
    }
    std::array<dtPolyRef, kMaxPolys> corridor{};
    int corridorSize = 0;
    query->findPath(start, end, startPoint.data(), endPoint.data(), &by, corridor.data(), &corridorSize, kMaxPolys);
    if (corridorSize == 0) {
        return {};
    }
    // When the end cannot be reached, the corridor stops at the nearest polygon to it.
    if (corridor[static_cast<std::size_t>(corridorSize - 1)] != end) {
        query->closestPointOnPoly(corridor[static_cast<std::size_t>(corridorSize - 1)], &to.x, endPoint.data(),
                                  nullptr);
    }
    std::array<float, kMaxPolys * 3> straight{};
    int straightSize = 0;
    query->findStraightPath(startPoint.data(), endPoint.data(), corridor.data(), corridorSize, straight.data(), nullptr,
                            nullptr, &straightSize, kMaxPolys);
    std::vector<glm::vec3> path;
    path.reserve(static_cast<std::size_t>(straightSize));
    for (int index = 0; index < straightSize; ++index) {
        path.emplace_back(straight[static_cast<std::size_t>(index) * 3],
                          straight[static_cast<std::size_t>(index) * 3 + 1],
                          straight[static_cast<std::size_t>(index) * 3 + 2]);
    }
    return path;
}

std::vector<glm::vec3> NavMesh::FindPath(const glm::vec3& from, const glm::vec3& to, NavWays ways) const {
    return m_impl->FindPath(from, to, ways == kNoWays ? m_impl->filter : Impl::FilterFor(ways));
}

std::vector<glm::vec3> NavMesh::FindPathThroughDoors(const glm::vec3& from, const glm::vec3& to) const {
    return m_impl->FindPath(from, to, m_impl->throughDoors);
}

std::optional<glm::vec3> NavMesh::NearestPoint(const glm::vec3& point, const glm::vec3& reach) const {
    dtPolyRef polygon = 0;
    glm::vec3 nearest{0.0f};
    m_impl->query->findNearestPoly(&point.x, &reach.x, &m_impl->roundAll, &polygon, &nearest.x);
    return polygon != 0 ? std::optional<glm::vec3>(nearest) : std::nullopt;
}

void NavMesh::Impl::Block(const dtMeshTile& tile, const NavBox& box, bool blocked) {
    const dtPolyRef base = mesh->getPolyRefBase(&tile);
    for (int polyIndex = 0; polyIndex < tile.header->polyCount; ++polyIndex) {
        const dtPoly& poly = tile.polys[polyIndex];
        if (poly.getArea() != kDoorArea) {
            continue;
        }
        glm::vec3 center{0.0f};
        for (int vertex = 0; vertex < poly.vertCount; ++vertex) {
            const float* at = &tile.verts[poly.verts[vertex] * 3];
            center += glm::vec3(at[0], at[1], at[2]);
        }
        center /= static_cast<float>(std::max<int>(poly.vertCount, 1));
        if (glm::all(glm::greaterThanEqual(center, box.low)) && glm::all(glm::lessThanEqual(center, box.high))) {
            const dtPolyRef reference = base | static_cast<dtPolyRef>(polyIndex);
            unsigned short flags = 0;
            mesh->getPolyFlags(reference, &flags);
            mesh->setPolyFlags(reference, blocked ? (flags | kShut) : (flags & ~kShut));
        }
    }
}

void NavMesh::SetBlocked(const glm::vec3& low, const glm::vec3& high, bool blocked) {
    const dtNavMesh& mesh = *m_impl->mesh;
    ++m_impl->changes;
    // A tile built again shuts the same.
    std::erase_if(m_impl->shut, [&](const NavBox& box) { return box.low == low && box.high == high; });
    if (blocked) {
        m_impl->shut.push_back({low, high});
    }
    for (int tileIndex = 0; tileIndex < mesh.getMaxTiles(); ++tileIndex) {
        if (const dtMeshTile* tile = mesh.getTile(tileIndex); tile != nullptr && tile->header != nullptr) {
            m_impl->Block(*tile, {low, high}, blocked);
        }
    }
}

NavObstacle NavObstacle::Around(std::span<const glm::vec3> corners) {
    NavObstacle obstacle;
    if (corners.empty()) {
        return obstacle;
    }
    obstacle.low = corners.front().y;
    obstacle.high = corners.front().y;
    std::vector<glm::vec2> points;
    for (const glm::vec3& corner : corners) {
        obstacle.low = std::min(obstacle.low, corner.y);
        obstacle.high = std::max(obstacle.high, corner.y);
        points.emplace_back(corner.x, corner.z);
    }
    // Andrew's monotone chain.
    std::ranges::sort(points, [](const glm::vec2& one, const glm::vec2& other) {
        return one.x < other.x || (one.x == other.x && one.y < other.y);
    });
    const auto half = [&obstacle](auto from, auto to) {
        const std::size_t first = obstacle.outline.size();
        for (; from != to; ++from) {
            std::vector<glm::vec2>& outline = obstacle.outline;
            while (outline.size() >= first + 2) {
                const glm::vec2 one = outline[outline.size() - 1] - outline[outline.size() - 2];
                const glm::vec2 other = *from - outline[outline.size() - 1];
                if ((one.x * other.y) - (one.y * other.x) > 1e-7f) {
                    break;
                }
                outline.pop_back();
            }
            outline.push_back(*from);
        }
        obstacle.outline.pop_back(); // The other half's first.
    };
    half(points.begin(), points.end());
    half(points.rbegin(), points.rend());
    return obstacle;
}

void NavMesh::Impl::Touch(const NavObstacle& obstacle) {
    if (obstacle.outline.empty()) {
        return;
    }
    const float wide = static_cast<float>(recast.tileSize) * recast.cs;
    const float around = (static_cast<float>(recast.borderSize) * recast.cs) + config.agentRadius;
    glm::vec2 low = obstacle.outline.front();
    glm::vec2 high = low;
    for (const glm::vec2& point : obstacle.outline) {
        low = glm::min(low, point);
        high = glm::max(high, point);
    }
    const auto tileOf = [wide](float at, float least) { return static_cast<int>(std::floor((at - least) / wide)); };
    for (int y = std::max(tileOf(low.y - around, recast.bmin[2]), 0);
         y <= std::min(tileOf(high.y + around, recast.bmin[2]), along - 1); ++y) {
        for (int x = std::max(tileOf(low.x - around, recast.bmin[0]), 0);
             x <= std::min(tileOf(high.x + around, recast.bmin[0]), across - 1); ++x) {
            TileAt(x, y).changed = true;
        }
    }
}

NavObstacleId NavMesh::AddObstacle(const NavObstacle& obstacle) {
    const NavObstacleId id = ++m_impl->lastObstacle;
    m_impl->obstacles.emplace(id, obstacle);
    m_impl->Touch(obstacle);
    return id;
}

void NavMesh::MoveObstacle(NavObstacleId id, const NavObstacle& obstacle) {
    if (const auto found = m_impl->obstacles.find(id); found != m_impl->obstacles.end()) {
        m_impl->Touch(found->second);
        found->second = obstacle;
        m_impl->Touch(obstacle);
    }
}

void NavMesh::RemoveObstacle(NavObstacleId id) {
    if (const auto found = m_impl->obstacles.find(id); found != m_impl->obstacles.end()) {
        m_impl->Touch(found->second);
        m_impl->obstacles.erase(found);
    }
}

std::size_t NavMesh::Rebuild(std::size_t most) {
    std::size_t left = 0;
    for (int y = 0; y < m_impl->along; ++y) {
        for (int x = 0; x < m_impl->across; ++x) {
            if (!m_impl->TileAt(x, y).changed) {
                continue;
            }
            if (most == 0) {
                ++left;
                continue;
            }
            DAI_PROFILE_SCOPE("navigation::Rebuild");
            --most;
            ++m_impl->changes;
            if (const core::Result<void> built = m_impl->BuildTile(x, y); !built) {
                DAI_LOG_WARNING(kModule, "Nobody walks at a place that changed: {}", core::Format(built.error()));
            }
        }
    }
    return left;
}

std::vector<std::uint32_t> NavMesh::JoinedLinks() const {
    std::vector<std::uint32_t> joined;
    const dtNavMesh& mesh = *m_impl->mesh;
    for (int tileIndex = 0; tileIndex < mesh.getMaxTiles(); ++tileIndex) {
        const dtMeshTile* tile = mesh.getTile(tileIndex);
        if (tile == nullptr || tile->header == nullptr) {
            continue;
        }
        for (int index = 0; index < tile->header->offMeshConCount; ++index) {
            const dtOffMeshConnection& link = tile->offMeshCons[index];
            // Its own polygon leads to one at each of its ends.
            std::array<bool, 2> ends{};
            for (unsigned int next = tile->polys[link.poly].firstLink; next != DT_NULL_LINK;
                 next = tile->links[next].next) {
                ends[tile->links[next].edge == 0 ? 0 : 1] = true;
            }
            if (ends[0] && ends[1]) {
                joined.push_back(link.userId);
            }
        }
    }
    std::ranges::sort(joined);
    return joined;
}

std::size_t NavMesh::PolygonCount() const {
    std::size_t count = 0;
    const dtNavMesh& mesh = *m_impl->mesh;
    for (int tileIndex = 0; tileIndex < mesh.getMaxTiles(); ++tileIndex) {
        if (const dtMeshTile* tile = mesh.getTile(tileIndex); tile != nullptr && tile->header != nullptr) {
            count += static_cast<std::size_t>(tile->header->polyCount);
        }
    }
    return count;
}

std::vector<glm::vec3> NavMesh::Edges() const {
    std::vector<glm::vec3> edges;
    const dtNavMesh& mesh = *m_impl->mesh;
    for (int tileIndex = 0; tileIndex < mesh.getMaxTiles(); ++tileIndex) {
        const dtMeshTile* tile = mesh.getTile(tileIndex);
        if (tile == nullptr || tile->header == nullptr) {
            continue;
        }
        for (int polyIndex = 0; polyIndex < tile->header->polyCount; ++polyIndex) {
            const dtPoly& poly = tile->polys[polyIndex];
            if (poly.getType() != DT_POLYTYPE_GROUND) {
                continue;
            }
            for (int vertex = 0; vertex < poly.vertCount; ++vertex) {
                const float* from = &tile->verts[poly.verts[vertex] * 3];
                const float* to = &tile->verts[poly.verts[(vertex + 1) % poly.vertCount] * 3];
                edges.emplace_back(from[0], from[1], from[2]);
                edges.emplace_back(to[0], to[1], to[2]);
            }
        }
    }
    return edges;
}

double NavMesh::BuildSeconds() const {
    return m_impl->seconds;
}

} // namespace daidalos::navigation
