// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/navigation/Crowd.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <DetourCrowd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "NavMeshImpl.hpp"

namespace daidalos::navigation {

namespace {

constexpr std::string_view kModule = "navigation";
// The widest body: Detour sizes its grid by it.
constexpr float kWidest = 1.0f;
// A body this far from where the crowd thinks it is, or this far above or below, was put elsewhere: it enters again.
constexpr float kPutElsewhere = 1.0f;
constexpr float kOtherFloor = 2.0f;
// From the end of its way, across the ground, a body has arrived.
constexpr float kArrived = 0.4f;
// A target that moves drags the end of the way along. Once it is this far from where the way was asked to, another way
// is looked for; not sooner than so many seconds after the last, or a long one would never be found.
constexpr float kTargetMoved = 1.0f;
constexpr float kAskAgain = 0.5f;
constexpr float kGiveUpAsking = 3.0f;
// Under this share of the speed it wants, a body is held by others.
constexpr float kHeld = 0.2f;

float Across(const glm::vec3& vector) {
    return std::hypot(vector.x, vector.z);
}

glm::vec3 Point(const float* at) {
    return {at[0], at[1], at[2]};
}

core::Error Fail(const std::string& message) {
    return core::Error{core::ErrorCode::InvalidArgument, kModule, message};
}

struct FreeCrowd {
    void operator()(dtCrowd* crowd) const { dtFreeCrowd(crowd); }
};

} // namespace

struct Crowd::Impl {
    struct Slot {
        std::uint32_t entry = 0;
        bool used = false;
        bool placed = false;
        /// Where it was asked to go, how long ago, and the doors as they were.
        std::optional<glm::vec3> asked;
        float sinceAsked = 0.0f;
        std::uint32_t doors = 0;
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
        parameters.radius = std::min(body.radius, kWidest);
        parameters.height = body.height;
        // The body's own turning and stopping slow it: the crowd only says where to.
        parameters.maxAcceleration = 100.0f;
        parameters.collisionQueryRange = parameters.radius * 12.0f;
        parameters.pathOptimizationRange = parameters.radius * 30.0f;
        parameters.obstacleAvoidanceType = 0;
        // Not its separation: that pushes away from anyone within the range above, and whoever has to walk past
        // another slows down to nothing. The avoidance keeps them apart.
        parameters.updateFlags =
            DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO;
        return parameters;
    }

    NavMesh::Impl* mesh = nullptr;
    std::unique_ptr<dtCrowd, FreeCrowd> crowd;
    std::vector<Slot> slots;
    std::uint32_t entries = 0;
};

Crowd::Crowd(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
Crowd::Crowd(Crowd&& other) noexcept = default;
Crowd& Crowd::operator=(Crowd&& other) noexcept = default;
Crowd::~Crowd() = default;

core::Result<Crowd> Crowd::Create(NavMesh& mesh, int most) {
    auto impl = std::make_unique<Impl>();
    impl->mesh = mesh.m_impl.get();
    impl->crowd.reset(dtAllocCrowd());
    if (most <= 0 || impl->crowd == nullptr || !impl->crowd->init(most, kWidest, impl->mesh->mesh)) {
        return tl::unexpected(Fail("Cannot start the crowd"));
    }
    *impl->crowd->getEditableFilter(0) = impl->mesh->filter;
    impl->slots.resize(static_cast<std::size_t>(most));
    return Crowd(std::move(impl));
}

bool Crowd::Place(CrowdMember& member, const CrowdBody& body) {
    Impl& impl = *m_impl;
    if (impl.Holds(member)) {
        const dtCrowdAgent& agent = *impl.crowd->getAgent(member.slot);
        const glm::vec3 off = body.feet - Point(agent.npos);
        if (Across(off) > kPutElsewhere || std::abs(off.y) > kOtherFloor) {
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
    impl.SlotOf(member).placed = true;
    return true;
}

bool Crowd::GoTo(const CrowdMember& member, const glm::vec3& target, float speed) {
    Impl& impl = *m_impl;
    if (!impl.Holds(member)) {
        return false;
    }
    dtCrowdAgent& agent = *impl.crowd->getEditableAgent(member.slot);
    agent.params.maxSpeed = std::max(speed, 0.01f);
    Impl::Slot& slot = impl.SlotOf(member);

    const bool found = agent.targetState == DT_CROWDAGENT_TARGET_VALID;
    const bool failed = agent.targetState == DT_CROWDAGENT_TARGET_FAILED;
    const float moved = slot.asked.has_value() ? glm::distance(*slot.asked, target) : 0.0f;
    const bool again = slot.asked.has_value() && slot.sinceAsked >= kAskAgain &&
                       (failed || ((found || slot.sinceAsked >= kGiveUpAsking) &&
                                   (moved > kTargetMoved || slot.doors != impl.mesh->doors)));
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
        slot.doors = impl.mesh->doors;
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
        return {.state = State::Asking, .velocity = velocity};
    }
    if (Across(Point(agent.corridor.getTarget()) - Point(agent.npos)) < kArrived &&
        agent.corridor.getPathCount() <= 3) {
        return {.state = State::Arrived, .velocity = velocity};
    }
    const bool held = Across(velocity) < kHeld * std::min(agent.desiredSpeed, agent.params.maxSpeed);
    return {.state = held ? State::Held : State::Walking, .velocity = velocity};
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
}

int Crowd::Count() const {
    return static_cast<int>(std::ranges::count_if(m_impl->slots, [](const Impl::Slot& slot) { return slot.used; }));
}

} // namespace daidalos::navigation
