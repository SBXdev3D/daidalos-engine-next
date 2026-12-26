// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Error.hpp>
#include <daidalos/navigation/NavMesh.hpp>

#include <glm/vec3.hpp>

#include <cstdint>
#include <memory>
#include <optional>

namespace daidalos::navigation {

/// A body's place in a crowd. Given by Crowd::Place, kept by the body, and of no use once it left.
struct CrowdMember {
    int slot = -1;
    std::uint32_t entry = 0;
};

/// A body as it is on this step: where it was moved, and how fast.
struct CrowdBody {
    glm::vec3 feet{0.0f};
    glm::vec3 velocity{0.0f};
    float radius = 0.3f;
    float height = 1.8f;
    /// The ways off the mesh it can take (ADR-0224).
    NavWays ways = kNoWays;
};

/// A link its way goes by, which it is at.
struct CrowdCrossing {
    /// Its place in the list given to NavMesh::Build.
    std::uint32_t link = 0;
    /// It is at the link's end, and goes to where the link comes from.
    bool backwards = false;
};

/// What the crowd says to a body.
struct CrowdStride {
    enum class State : std::uint8_t {
        Standing, // It goes nowhere, or is not in the crowd.
        Asking,   // Its way is still being looked for.
        Walking,
        Held,    // It would walk, and others leave it no room.
        Arrived, // At the end of its way: where it goes, or the nearest point to it that can be reached.
        Lost,    // There is no way.
    };
    State state = State::Standing;
    /// Metres a second, across the ground.
    glm::vec3 velocity{0.0f};
    /// The speed it would have here with nobody in its way.
    float wanted = 0.0f;
    /// Set once it stands where a link starts. Whoever moves the body takes it over the link, or has it wait its turn;
    /// not placed meanwhile, it enters the crowd again on the other side.
    std::optional<CrowdCrossing> crosses;
};

/// Bodies that go their ways on a navigation mesh and keep out of each other's (ADR-0210): Detour's crowd, which gives
/// each a velocity. A way is walked as a curve (ADR-0212): each steers for a point some way ahead, rounds the corners
/// off the walls and goes through the middle of the doorways, slower the sharper the turn. It moves nobody: whoever
/// holds the bodies moves them, through its physics, and says where they are.
///
/// On each fixed step: Place every body, GoTo or Stop, read its StrideOf, move it; then Step once. What Step finds is
/// read on the next step. A body that was not placed during a step leaves the crowd.
class Crowd {
public:
    /// On a mesh that must outlive it. most: the bodies it can hold.
    [[nodiscard]] static core::Result<Crowd> Create(NavMesh& mesh, int most = 64);

    Crowd(Crowd&& other) noexcept;
    Crowd& operator=(Crowd&& other) noexcept;
    Crowd(const Crowd&) = delete;
    Crowd& operator=(const Crowd&) = delete;
    ~Crowd();

    /// Where a body is; one that is not in the crowd enters it. False when it cannot: off the mesh, or no room left.
    bool Place(CrowdMember& member, const CrowdBody& body);
    /// Where it goes, at most at a speed; stops: it slows down before the end of its way, and does not run past it.
    /// False when that is off the mesh: it stands.
    bool GoTo(const CrowdMember& member, const glm::vec3& target, float speed, bool stops = true);
    void Stop(const CrowdMember& member);
    [[nodiscard]] CrowdStride StrideOf(const CrowdMember& member) const;
    /// Finds ways, a bounded amount on each step, and the velocities.
    void Step(float seconds);

    [[nodiscard]] int Count() const;

private:
    struct Impl;
    explicit Crowd(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

} // namespace daidalos::navigation
