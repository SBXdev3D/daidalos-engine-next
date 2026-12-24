// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/navigation/NavMesh.hpp>

#include <DetourNavMesh.h>
#include <DetourNavMeshQuery.h>

#include <cstdint>
#include <vector>

namespace daidalos::navigation {

struct NavMesh::Impl {
    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl() {
        dtFreeNavMeshQuery(query);
        dtFreeNavMesh(mesh);
    }
    dtNavMesh* mesh = nullptr;
    dtNavMeshQuery* query = nullptr;
    dtQueryFilter filter;
    /// The same, through the shut doors too.
    dtQueryFilter throughDoors;
    [[nodiscard]] std::vector<glm::vec3> FindPath(const glm::vec3& from, const glm::vec3& to,
                                                  const dtQueryFilter& by) const;
    double seconds = 0.0;
    /// One more each time a door is shut or opened: ways found before may not be the best any more.
    std::uint32_t doors = 0;
};

} // namespace daidalos::navigation
