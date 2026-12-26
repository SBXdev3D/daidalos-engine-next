// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/navigation/Crowd.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <DetourCommon.h>
#include <DetourCrowd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "NavMeshImpl.hpp"

namespace daidalos::navigation {

namespace {

constexpr std::string_view kModule = "navigation";
// The widest body: Detour sizes its grid by it.
constexpr float kWidest = 1.0f;
// What Detour is told of a body's width: within twice that of a link, it would take the body over it itself. It divides
// by it, so it is not none.
constexpr float kNoRadius = 1e-3f;
// The walls near a body it keeps off: as many as Detour looks up.
constexpr int kMostWalls = 8;
// A body this far from where the crowd thinks it is, or this far above or below, was put elsewhere: it enters again.
constexpr float kPutElsewhere = 1.0f;
constexpr float kOtherFloor = 2.0f;
// From the end of its way, across the ground, a body has arrived.
// A little more than it keeps off the walls (kOffWalls): the end of a way that cannot go further is against one.
constexpr float kArrived = 0.45f;
// From where a link starts, it is at it.
constexpr float kAtLink = 0.55f;
// A target that moves drags the end of the way along. Once it is this far from where the way was asked to, another way
// is looked for; not sooner than so many seconds after the last, or a long one would never be found.
constexpr float kTargetMoved = 1.0f;
constexpr float kAskAgain = 0.5f;
constexpr float kGiveUpAsking = 3.0f;
// Under this share of the speed it wants, a body is held by others.
constexpr float kHeld = 0.2f;

// A body steers for the point of its way this far ahead, and so many seconds of its speed more (ADR-0212).
constexpr float kLookAhead = 0.35f;
constexpr float kLookAheadSeconds = 0.45f;
constexpr float kFarthestLook = 2.5f;
// It keeps this far off the edge of the mesh, or in the middle of what room there is.
constexpr float kOffWalls = 0.4f;
// Where it cannot walk to its point ahead, it takes a nearer one.
constexpr float kNearer = 0.7f;
constexpr int kTries = 5;
// Another body this far, or this near: it keeps to the middle, or gives it up.
constexpr float kOthersFar = 3.0f;
constexpr float kOthersNear = 1.5f;
// A turn is counted over so many metres before and after a corner: two halves of a right angle, near each other, are
// a right angle.
constexpr float kTurnOver = 0.6f;
// Its share of its speed on stairs, and between which slopes it comes down to that.
constexpr float kStairsSpeed = 0.7f;
constexpr float kFlat = 0.25f;
constexpr float kSteep = 0.4f;
// Its share of its speed round a corner of a right angle or more; and in a doorway: where the mesh is this narrow.
constexpr float kCornerSpeed = 0.55f;
constexpr float kRightAngle = 1.5707963f;
constexpr float kDoorwaySpeed = 0.85f;
constexpr float kDoorwayWidth = 0.7f;
// Seconds in which it slows from its full speed to a stop.
constexpr float kBrakes = 0.6f;

float Across(const glm::vec3& vector) {
    return std::hypot(vector.x, vector.z);
}

glm::vec3 Point(const float* at) {
    return {at[0], at[1], at[2]};
}

/// Across the ground, 1 m long; zero from a point to itself.
glm::vec3 Direction(const glm::vec3& from, const glm::vec3& to) {
    const glm::vec3 flat(to.x - from.x, 0.0f, to.z - from.z);
    const float length = glm::length(flat);
    return length > 1e-4f ? flat / length : glm::vec3(0.0f);
}

/// The angle a way turns by, between two directions.
float TurnBetween(const glm::vec3& one, const glm::vec3& other) {
    if (one == glm::vec3(0.0f) || other == glm::vec3(0.0f)) {
        return 0.0f;
    }
    return std::acos(std::clamp(glm::dot(one, other), -1.0f, 1.0f));
}

core::Error Fail(const std::string& message) {
    return core::Error{core::ErrorCode::InvalidArgument, kModule, message};
}

/// A way across the ground, point by point.
struct Way {
    std::array<glm::vec3, DT_CROWDAGENT_MAX_CORNERS + 1> points{};
    std::size_t count = 0;

    /// The point so far along it, or its end.
    [[nodiscard]] glm::vec3 At(float distance) const {
        distance = std::max(distance, 0.0f);
        for (std::size_t index = 1; index < count; ++index) {
            const float length = Across(points[index] - points[index - 1]);
            if (length > distance) {
                return glm::mix(points[index - 1], points[index], distance / length);
            }
            distance -= length;
        }
        return points[count - 1];
    }
};

struct FreeCrowd {
    void operator()(dtCrowd* crowd) const { dtFreeCrowd(crowd); }
};

} // namespace

struct Crowd::Impl {
    struct Slot {
        std::uint32_t entry = 0;
        bool used = false;
        bool placed = false;
        /// Where it was asked to go, how long ago, and the mesh as it was.
        std::optional<glm::vec3> asked;
        float sinceAsked = 0.0f;
        std::uint32_t changes = 0;
        bool stops = true;
        /// How wide it is, which Detour is not told (kNoRadius).
        float radius = 0.0f;
    };

    [[nodiscard]] bool Holds(const CrowdMember& member) const {
        return member.slot >= 0 && static_cast<std::size_t>(member.slot) < slots.size() &&
               slots[static_cast<std::size_t>(member.slot)].used &&
               slots[static_cast<std::size_t>(member.slot)].entry == member.entry;
    }
    [[nodiscard]] Slot& SlotOf(const CrowdMember& member) { return slots[static_cast<std::size_t>(member.slot)]; }
    void Remove(int slot) {
        crowd->removeAgent(slot);
        slots[static_cast<std::size_t>(slot)].used = false;
        slots[static_cast<std::size_t>(slot)].asked.reset();
    }
    [[nodiscard]] static dtCrowdAgentParams Parameters(const CrowdBody& body) {
        dtCrowdAgentParams parameters{};
        const float radius = std::min(body.radius, kWidest);
        parameters.radius = kNoRadius;
        parameters.height = body.height;
        // Detour goes on with the speed the body has: where to, and how fast, is Steer's and Avoid's.
        parameters.maxAcceleration = 0.0f;
        parameters.collisionQueryRange = radius * 12.0f;
        parameters.pathOptimizationRange = radius * 30.0f;
        parameters.obstacleAvoidanceType = 0;
        // A filter for each set of ways (Create).
        parameters.queryFilterType = body.ways & kEveryWay;
        // Not its avoidance, which has to know where Steer goes: Avoid asks it. And not its separation: that pushes
        // away from anyone within the range above, and whoever has to walk past another slows down to nothing.
        // Step shortens its way to what it sees, as Detour would, but not through what gives.
        parameters.updateFlags = DT_CROWD_OPTIMIZE_TOPO;
        return parameters;
    }

    /// How far one can go on the mesh from a point in a direction, up to a distance.
    [[nodiscard]] float RoomFrom(const glm::vec3& point, const glm::vec3& direction, float most) const;
    /// Whether its way goes next by something that gives.
    [[nodiscard]] bool GoesByWhatGives(const dtCrowdAgent& agent) const;
    /// How far on the way to a point there is nothing but mesh, 0 to 1.
    [[nodiscard]] float ClearTo(const dtCrowdAgent& agent, const glm::vec3& point) const;
    /// Moves a point off the walls near it, or to the middle between two; how far off them that is, at most
    /// kOffWalls. It is moved by no more than so much.
    float OffWalls(glm::vec3& point, float most) const;
    /// The velocity it would have alone, along its way.
    [[nodiscard]] glm::vec3 Steer(const dtCrowdAgent& agent, bool stops) const;
    /// The link it stands at, if its way goes by one next.
    [[nodiscard]] std::optional<CrowdCrossing> CrossingOf(const dtCrowdAgent& agent) const;
    /// The same, out of the others' way.
    void Avoid(dtCrowdAgent& agent, float radius);

    NavMesh::Impl* mesh = nullptr;
    dtObstacleAvoidanceQuery avoidance;
    std::unique_ptr<dtCrowd, FreeCrowd> crowd;
    std::vector<Slot> slots;
    std::uint32_t entries = 0;
};

float Crowd::Impl::RoomFrom(const glm::vec3& point, const glm::vec3& direction, float most) const {
    constexpr std::array<float, 3> kReach{0.1f, 1.0f, 0.1f};
    dtPolyRef polygon = 0;
    glm::vec3 from{0.0f};
    // A little off the edge: a corner of the mesh is on the edge of several polygons.
    const glm::vec3 start = point + (direction * 0.02f);
    mesh->query->findNearestPoly(&start.x, kReach.data(), &mesh->filter, &polygon, &from.x);
    if (polygon == 0) {
        return 0.0f;
    }
    const glm::vec3 to = from + (direction * most);
    glm::vec3 normal{0.0f};
    float reached = 0.0f;
    int count = 0;
    mesh->query->raycast(polygon, &from.x, &to.x, &mesh->filter, &reached, &normal.x, nullptr, &count, 0);
    return std::min(reached, 1.0f) * most;
}

bool Crowd::Impl::GoesByWhatGives(const dtCrowdAgent& agent) const {
    constexpr int kNext = 4;
    const std::span<const dtPolyRef> way(agent.corridor.getPath(),
                                         static_cast<std::size_t>(std::min(agent.corridor.getPathCount(), kNext)));
    return std::ranges::any_of(way, [this](dtPolyRef polygon) {
        unsigned short flags = 0;
        mesh->mesh->getPolyFlags(polygon, &flags);
        return (flags & kGives) != 0;
    });
}

float Crowd::Impl::ClearTo(const dtCrowdAgent& agent, const glm::vec3& point) const {
    glm::vec3 normal{0.0f};
    float reached = 0.0f;
    int count = 0;
    mesh->query->raycast(agent.corridor.getFirstPoly(), agent.npos, &point.x,
                         GoesByWhatGives(agent) ? &mesh->filter : &mesh->roundAll, &reached, &normal.x, nullptr, &count,
                         0);
    return std::min(reached, 1.0f);
}

float Crowd::Impl::OffWalls(glm::vec3& point, float most) const {
    constexpr std::array<float, 3> kReach{0.5f, 1.0f, 0.5f};
    dtPolyRef polygon = 0;
    glm::vec3 on{0.0f};
    mesh->query->findNearestPoly(&point.x, kReach.data(), &mesh->filter, &polygon, &on.x);
    if (polygon == 0) {
        return 0.0f;
    }
    point = on;
    if (most <= 0.0f) {
        return kOffWalls;
    }
    float distance = kOffWalls;
    glm::vec3 wall{0.0f};
    glm::vec3 normal{0.0f};
    mesh->query->findDistanceToWall(polygon, &on.x, kOffWalls, &mesh->filter, &distance, &wall.x, &normal.x);
    const glm::vec3 away = Direction(wall, on);
    if (distance >= kOffWalls || away == glm::vec3(0.0f)) {
        return std::min(distance, kOffWalls);
    }
    // As far off the wall on the other side, where there is one so near.
    const float room = distance + RoomFrom(on, away, (2.0f * kOffWalls) - distance);
    const float off = std::max(0.5f * room, distance);
    point += away * std::min(off - distance, most);
    return off;
}

glm::vec3 Crowd::Impl::Steer(const dtCrowdAgent& agent, bool stops) const {
    if (agent.ncorners == 0) {
        return glm::vec3(0.0f);
    }
    const glm::vec3 feet = Point(agent.npos);
    const float pace = agent.params.maxSpeed;
    const float brakes = pace / kBrakes;
    Way way{.points = {feet}, .count = static_cast<std::size_t>(agent.ncorners) + 1};
    for (std::size_t index = 1; index < way.count; ++index) {
        way.points[index] = Point(&agent.cornerVerts[(index - 1) * 3]);
    }

    float look = std::min(kLookAhead + (kLookAheadSeconds * Across(Point(agent.vel))), kFarthestLook);
    // With others near, the middle is not its own: they pass on each side of it.
    float alone = 1.0f;
    for (int index = 0; index < agent.nneis; ++index) {
        const float apart = Across(Point(crowd->getAgent(agent.neis[index].idx)->npos) - feet);
        alone = std::min(alone, glm::smoothstep(kOthersNear, kOthersFar, apart));
    }
    const float offWalls = kOffWalls * alone;
    // Slow enough, once it begins to round a corner, for how much the way turns there; before, for the room left to
    // brake in.
    float speed = pace;
    float distance = 0.0f;
    for (std::size_t index = 1; index < way.count; ++index) {
        distance += Across(way.points[index] - way.points[index - 1]);
        const float turn = TurnBetween(Direction(way.At(distance - kTurnOver), way.points[index]),
                                       Direction(way.points[index], way.At(distance + kTurnOver)));
        const float there = pace * glm::mix(1.0f, kCornerSpeed, std::min(turn / kRightAngle, 1.0f));
        speed = std::min(speed, std::sqrt((there * there) + (2.0f * brakes * std::max(distance - look, 0.0f))));
    }
    // And while it rounds it: the corner is not on the way any more once it is seen round, but the turn still is.
    const float turning =
        TurnBetween(Direction(glm::vec3(0.0f), Point(agent.vel)), Direction(way.At(look), way.At(look + kTurnOver)));
    speed = std::min(speed, pace * glm::mix(1.0f, kCornerSpeed, alone * std::min(turning / kRightAngle, 1.0f)));
    if (stops && (agent.cornerFlags[agent.ncorners - 1] & DT_STRAIGHTPATH_END) != 0) {
        speed = std::min(speed, std::sqrt(2.0f * brakes * distance));
    }

    // To the point ahead by way of the middle of that stretch, both off the walls: it swings out for a corner that
    // the straight line would graze. Nearer, where it cannot walk there straight.
    glm::vec3 ahead = way.points[1];
    float room = kOffWalls;
    for (int tries = 0; tries < kTries; ++tries, look *= kNearer) {
        glm::vec3 point = way.At(look);
        room = OffWalls(point, std::min(distance - look, offWalls));
        glm::vec3 middle = glm::mix(feet, point, 0.5f);
        room = std::min(room, OffWalls(middle, std::min(0.5f * distance, offWalls)));
        if (ClearTo(agent, middle) >= 1.0f) {
            ahead = middle;
            break;
        }
    }
    // In a doorway, or just before it.
    if (room < 0.5f * kDoorwayWidth) {
        speed = std::min(speed, pace * kDoorwaySpeed);
    }
    // Slower up and down stairs, and what is as steep (ADR-0215).
    const glm::vec3 climb = ahead - feet;
    const float slope = std::abs(climb.y) / std::max(Across(climb), 0.01f);
    speed = std::min(speed, pace * glm::mix(1.0f, kStairsSpeed, glm::smoothstep(kFlat, kSteep, slope)));
    return Direction(feet, ahead) * speed;
}

std::optional<CrowdCrossing> Crowd::Impl::CrossingOf(const dtCrowdAgent& agent) const {
    // The corners stop at a link.
    const int last = agent.ncorners - 1;
    if (last < 0 || (agent.cornerFlags[last] & DT_STRAIGHTPATH_OFFMESH_CONNECTION) == 0) {
        return std::nullopt;
    }
    const glm::vec3 start = Point(&agent.cornerVerts[last * 3]);
    const glm::vec3 off = start - Point(agent.npos);
    const dtOffMeshConnection* link = mesh->mesh->getOffMeshConnectionByRef(agent.cornerPolys[last]);
    if (link == nullptr || Across(off) > kAtLink || std::abs(off.y) > kOtherFloor) {
        return std::nullopt;
    }
    return CrowdCrossing{.link = link->userId,
                         .backwards =
                             glm::distance(start, Point(&link->pos[3])) < glm::distance(start, Point(link->pos))};
}

void Crowd::Impl::Avoid(dtCrowdAgent& agent, float radius) {
    if (agent.nneis == 0 || agent.desiredSpeed <= 0.0f) {
        std::copy_n(agent.dvel, 3, agent.nvel);
        return;
    }
    avoidance.reset();
    for (int index = 0; index < agent.nneis; ++index) {
        const int neighbour = agent.neis[index].idx;
        const dtCrowdAgent& other = *crowd->getAgent(neighbour);
        avoidance.addCircle(other.npos, slots[static_cast<std::size_t>(neighbour)].radius, other.vel, other.dvel);
    }
    for (int index = 0; index < agent.boundary.getSegmentCount(); ++index) {
        const float* segment = agent.boundary.getSegment(index);
        if (dtTriArea2D(agent.npos, segment, segment + 3) >= 0.0f) {
            avoidance.addSegment(segment, segment + 3);
        }
    }
    avoidance.sampleVelocityAdaptive(agent.npos, radius, agent.desiredSpeed, agent.vel, agent.dvel, agent.nvel,
                                     crowd->getObstacleAvoidanceParams(0));
}

Crowd::Crowd(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
Crowd::Crowd(Crowd&& other) noexcept = default;
Crowd& Crowd::operator=(Crowd&& other) noexcept = default;
Crowd::~Crowd() = default;

core::Result<Crowd> Crowd::Create(NavMesh& mesh, int most) {
    auto impl = std::make_unique<Impl>();
    impl->mesh = mesh.m_impl.get();
    impl->crowd.reset(dtAllocCrowd());
    if (most <= 0 || impl->crowd == nullptr || !impl->crowd->init(most, kWidest, impl->mesh->mesh) ||
        !impl->avoidance.init(DT_CROWDAGENT_MAX_NEIGHBOURS, kMostWalls)) {
        return tl::unexpected(Fail("Cannot start the crowd"));
    }
    static_assert(kEveryWay < DT_CROWD_MAX_QUERY_FILTER_TYPE);
    for (unsigned ways = 0; ways <= kEveryWay; ++ways) {
        *impl->crowd->getEditableFilter(static_cast<int>(ways)) = NavMesh::Impl::FilterFor(static_cast<NavWays>(ways));
    }
    impl->slots.resize(static_cast<std::size_t>(most));
    return Crowd(std::move(impl));
}

bool Crowd::Place(CrowdMember& member, const CrowdBody& body) {
    Impl& impl = *m_impl;
    if (impl.Holds(member)) {
        const dtCrowdAgent& agent = *impl.crowd->getAgent(member.slot);
        const glm::vec3 off = body.feet - Point(agent.npos);
        // Or the mesh under it is no longer the one it stood on.
        if (Across(off) > kPutElsewhere || std::abs(off.y) > kOtherFloor ||
            agent.state != DT_CROWDAGENT_STATE_WALKING ||
            !impl.mesh->mesh->isValidPolyRef(agent.corridor.getFirstPoly())) {
            impl.Remove(member.slot);
        }
    }
    if (!impl.Holds(member)) {
        const dtCrowdAgentParams parameters = Impl::Parameters(body);
        const int slot = impl.crowd->addAgent(&body.feet.x, &parameters);
        if (slot < 0) {
            member = {};
            return false;
        }
        impl.slots[static_cast<std::size_t>(slot)] = {.entry = ++impl.entries, .used = true};
        member = {.slot = slot, .entry = impl.entries};
        if (impl.crowd->getAgent(slot)->state != DT_CROWDAGENT_STATE_WALKING) {
            impl.Remove(slot); // Off the mesh.
            member = {};
            return false;
        }
    }
    // The crowd moved it by its own reckoning: where the physics took it is what counts.
    dtCrowdAgent& agent = *impl.crowd->getEditableAgent(member.slot);
    agent.corridor.movePosition(&body.feet.x, impl.mesh->query, &impl.mesh->filter);
    const glm::vec3 at = Point(agent.corridor.getPos());
    const glm::vec3 velocity(body.velocity.x, 0.0f, body.velocity.z);
    std::copy_n(&at.x, 3, agent.npos);
    std::copy_n(&velocity.x, 3, agent.vel);
    agent.params.queryFilterType = body.ways & kEveryWay;
    Impl::Slot& slot = impl.SlotOf(member);
    slot.radius = std::min(body.radius, kWidest);
    slot.placed = true;
    return true;
}

bool Crowd::GoTo(const CrowdMember& member, const glm::vec3& target, float speed, bool stops) {
    Impl& impl = *m_impl;
    if (!impl.Holds(member)) {
        return false;
    }
    dtCrowdAgent& agent = *impl.crowd->getEditableAgent(member.slot);
    agent.params.maxSpeed = std::max(speed, 0.01f);
    Impl::Slot& slot = impl.SlotOf(member);
    slot.stops = stops;

    const bool found = agent.targetState == DT_CROWDAGENT_TARGET_VALID;
    const bool failed = agent.targetState == DT_CROWDAGENT_TARGET_FAILED;
    const float moved = slot.asked.has_value() ? glm::distance(*slot.asked, target) : 0.0f;
    const bool again = slot.asked.has_value() && slot.sinceAsked >= kAskAgain &&
                       (failed || ((found || slot.sinceAsked >= kGiveUpAsking) &&
                                   (moved > kTargetMoved || slot.changes != impl.mesh->changes)));
    if (!slot.asked.has_value() || again) {
        constexpr std::array<float, 3> kReach{2.0f, 4.0f, 2.0f};
        dtPolyRef polygon = 0;
        glm::vec3 nearest{0.0f};
        impl.mesh->query->findNearestPoly(&target.x, kReach.data(), &impl.mesh->filter, &polygon, &nearest.x);
        if (polygon == 0 || !impl.crowd->requestMoveTarget(member.slot, polygon, &nearest.x)) {
            Stop(member);
            return false;
        }
        slot.asked = target;
        slot.sinceAsked = 0.0f;
        slot.changes = impl.mesh->changes;
        return true;
    }
    if (found && !agent.partial && moved > 0.0f) {
        agent.corridor.moveTargetPosition(&target.x, impl.mesh->query, &impl.mesh->filter);
        agent.targetRef = agent.corridor.getLastPoly();
        std::copy_n(agent.corridor.getTarget(), 3, agent.targetPos);
    }
    return true;
}

void Crowd::Stop(const CrowdMember& member) {
    Impl& impl = *m_impl;
    if (impl.Holds(member)) {
        impl.crowd->resetMoveTarget(member.slot);
        impl.SlotOf(member).asked.reset();
    }
}

CrowdStride Crowd::StrideOf(const CrowdMember& member) const {
    using State = CrowdStride::State;
    const Impl& impl = *m_impl;
    if (!impl.Holds(member)) {
        return {};
    }
    const dtCrowdAgent& agent = *impl.crowd->getAgent(member.slot);
    const glm::vec3 velocity(agent.nvel[0], 0.0f, agent.nvel[2]);
    switch (agent.targetState) {
    case DT_CROWDAGENT_TARGET_NONE:
        return {};
    case DT_CROWDAGENT_TARGET_FAILED:
        return {.state = State::Lost};
    case DT_CROWDAGENT_TARGET_VALID:
        break;
    default:
        // The first stretch of the way is known before the rest.
        return {.state = State::Asking, .velocity = velocity, .wanted = agent.desiredSpeed};
    }
    const glm::vec3 left = Point(agent.corridor.getTarget()) - Point(agent.npos);
    if (Across(left) < kArrived && std::abs(left.y) < kOtherFloor && agent.corridor.getPathCount() <= 3) {
        return {.state = State::Arrived, .velocity = velocity, .wanted = agent.desiredSpeed};
    }
    const bool held = Across(velocity) < kHeld * agent.desiredSpeed;
    return {.state = held ? State::Held : State::Walking,
            .velocity = velocity,
            .wanted = agent.desiredSpeed,
            .crosses = impl.CrossingOf(agent)};
}

void Crowd::Step(float seconds) {
    DAI_PROFILE_SCOPE("navigation::Crowd");
    Impl& impl = *m_impl;
    for (std::size_t index = 0; index < impl.slots.size(); ++index) {
        Impl::Slot& slot = impl.slots[index];
        if (slot.used && !slot.placed) {
            impl.Remove(static_cast<int>(index));
        }
        slot.placed = false;
        slot.sinceAsked += seconds;
    }
    impl.crowd->update(seconds, nullptr);
    // Where all would go first, then each out of the others' way.
    for (std::size_t index = 0; index < impl.slots.size(); ++index) {
        dtCrowdAgent& agent = *impl.crowd->getEditableAgent(static_cast<int>(index));
        if (!impl.slots[index].used || agent.state != DT_CROWDAGENT_STATE_WALKING) {
            continue;
        }
        if (agent.ncorners > 0) {
            agent.corridor.optimizePathVisibility(&agent.cornerVerts[std::min(1, agent.ncorners - 1) * 3],
                                                  agent.params.pathOptimizationRange, impl.mesh->query,
                                                  &impl.mesh->roundAll);
        }
        const glm::vec3 alone = agent.targetState == DT_CROWDAGENT_TARGET_NONE
                                    ? glm::vec3(0.0f)
                                    : impl.Steer(agent, impl.slots[index].stops);
        std::copy_n(&alone.x, 3, agent.dvel);
        agent.desiredSpeed = glm::length(alone);
    }
    for (std::size_t index = 0; index < impl.slots.size(); ++index) {
        dtCrowdAgent& agent = *impl.crowd->getEditableAgent(static_cast<int>(index));
        if (impl.slots[index].used && agent.state == DT_CROWDAGENT_STATE_WALKING) {
            impl.Avoid(agent, impl.slots[index].radius);
        }
    }
}

int Crowd::Count() const {
    return static_cast<int>(std::ranges::count_if(m_impl->slots, [](const Impl::Slot& slot) { return slot.used; }));
}

} // namespace daidalos::navigation
