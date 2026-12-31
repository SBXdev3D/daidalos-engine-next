// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Movers.hpp>
#include <daidalos/scene/Systems.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace daidalos::scene {

namespace {

/// Meters: nearer than this to a stop, it is there.
constexpr float kThere = 0.0005f;
/// Meters: nearer than this to where it goes, it is put there. The jump is too small to feel.
constexpr float kArrived = 0.00005f;
/// The cosine between two parts of a way that count as one line: it does not slow down between them.
constexpr float kStraight = 0.999f;
/// How much harder than it starts it may brake, when sent back to a stop it is about to pass.
constexpr float kHardBrake = 1.5f;

math::Transform Pose(const glm::mat4& matrix) {
    math::Transform pose;
    pose.translation = glm::vec3(matrix[3]);
    pose.scale = {glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])),
                  glm::length(glm::vec3(matrix[2]))};
    if (glm::determinant(glm::mat3(matrix)) < 0.0f) {
        pose.scale.x = -pose.scale.x;
    }
    glm::mat3 axes(matrix);
    for (glm::length_t axis = 0; axis < 3; ++axis) {
        if (pose.scale[axis] != 0.0f) {
            axes[axis] /= pose.scale[axis];
        }
    }
    pose.rotation = glm::normalize(glm::quat_cast(axes));
    return pose;
}

MoverStop StopOf(const Mover& mover, std::size_t index) {
    return index == 0 ? MoverStop{} : mover.stops[index - 1];
}

/// Whether it can go through a stop without stopping: the way goes on in the same line, without a turn starting,
/// ending or changing there.
bool GoesThrough(const Mover& mover, std::size_t index) {
    if (index == 0 || index >= mover.stops.size()) {
        return false;
    }
    const MoverStop before = StopOf(mover, index - 1);
    const MoverStop at = StopOf(mover, index);
    const MoverStop after = StopOf(mover, index + 1);
    if (std::abs(glm::dot(before.turn, at.turn)) < 0.99999f || std::abs(glm::dot(at.turn, after.turn)) < 0.99999f) {
        return false;
    }
    const glm::vec3 in = at.offset - before.offset;
    const glm::vec3 out = after.offset - at.offset;
    return glm::dot(in, out) > kStraight * glm::length(in) * glm::length(out);
}

/// How far it may go one way before it has to stand: to where it goes, or to a corner of its way before that.
float FreeWay(const Mover& mover, const std::vector<float>& stops, float along, float target) {
    const bool on = target > along;
    float way = std::abs(target - along);
    for (std::size_t index = 0; index < stops.size(); ++index) {
        const float ahead = on ? stops[index] - along : along - stops[index];
        if (ahead > kThere && ahead < way && !GoesThrough(mover, index)) {
            way = ahead;
        }
    }
    return way;
}

/// The bodies it carries, where they are now that it has moved.
std::vector<physics::KinematicMove> Carried(const ecs::World& world, ecs::Entity mover) {
    std::vector<physics::KinematicMove> moves;
    std::vector<ecs::Entity> stack{mover};
    while (!stack.empty()) {
        const ecs::Entity entity = stack.back();
        stack.pop_back();
        if (const KinematicBody* body = world.TryGet<KinematicBody>(entity)) {
            const math::Transform pose = WorldPose(world, entity);
            moves.push_back({body->id, pose.translation, pose.rotation});
        }
        for (ecs::Entity child = world.FirstChild(entity); !child.IsNull(); child = world.NextSibling(child)) {
            stack.push_back(child);
        }
    }
    return moves;
}

void PutAt(ecs::World& world, ecs::Entity entity, const Mover& mover, const MoverState& state) {
    math::Transform& transform = world.Get<ecs::LocalTransform>(entity);
    const glm::vec3 scale = transform.scale;
    transform = MoverAt(mover, state.home, state.along);
    transform.scale = scale;
}

/// The stop it stands at, if it is at one.
std::optional<std::uint32_t> StandsAt(const std::vector<float>& stops, float along) {
    for (std::size_t index = 0; index < stops.size(); ++index) {
        if (std::abs(stops[index] - along) <= kThere) {
            return static_cast<std::uint32_t>(index);
        }
    }
    return std::nullopt;
}

/// The stop behind it, on its way towards the last stop or back: the one it stands at, if it is at one.
std::uint32_t StopBehind(const std::vector<float>& stops, float along, bool on) {
    std::uint32_t behind = on ? 0 : static_cast<std::uint32_t>(stops.size() - 1);
    for (std::uint32_t index = 0; index < stops.size(); ++index) {
        if (on && stops[index] <= along + kThere) {
            behind = index;
        } else if (!on && stops[index] >= along - kThere) {
            behind = index;
            break;
        }
    }
    return behind;
}

/// What a mover that stands decides: one that cycles goes on once it has waited.
void Wait(const Mover& mover, MoverState& state, const std::vector<float>& stops, float step) {
    if (state.to.has_value() || state.halted || !mover.cycle || stops.size() < 2) {
        return;
    }
    state.waited += step;
    if (state.waited < mover.wait) {
        return;
    }
    const std::uint32_t at = StandsAt(stops, state.along).value_or(StopBehind(stops, state.along, !state.back));
    if (at + 1 >= stops.size()) {
        state.back = true;
    } else if (at == 0) {
        state.back = false;
    }
    state.to = state.back ? at - 1 : at + 1;
    state.waited = 0.0f;
}

/// Its speed over the next step: up to its own, and down so as to stand where it has to.
float NextSpeed(const Mover& mover, const MoverState& state, float target, float way, float step) {
    if (!state.to.has_value()) {
        const float less = mover.acceleration * step;
        return state.speed > 0.0f ? std::max(state.speed - less, 0.0f) : std::min(state.speed + less, 0.0f);
    }
    // The speed from which braking as it starts ends just there.
    const float braking = mover.acceleration * (std::sqrt((step * step) + (2.0f * way / mover.acceleration)) - step);
    const float wanted = std::copysign(std::min(mover.speed, braking), target - state.along);
    const bool slows = std::abs(wanted) < std::abs(state.speed) || wanted * state.speed < 0.0f;
    const float change = mover.acceleration * step * (slows ? kHardBrake : 1.0f);
    return std::clamp(wanted, state.speed - change, state.speed + change);
}

void MoveOne(ecs::World& world, const physics::PhysicsWorld& physics, ecs::Entity entity, float step,
             std::vector<MoverEvent>& events) {
    const Mover& mover = world.Get<Mover>(entity);
    MoverState& state = world.Get<MoverState>(entity);
    const std::vector<float> stops = StopsAlong(mover);
    if (state.held && state.speed == 0.0f && StandsAt(stops, state.along).has_value()) {
        return;
    }
    Wait(mover, state, stops, step);
    if (!state.to.has_value() && state.speed == 0.0f) {
        return;
    }
    const float target = state.to.has_value() ? stops[*state.to] : state.along;
    if (state.blocked) {
        state.waited += step;
        if (state.waited < mover.wait) {
            return;
        }
        state.blocked = false;
        state.waited = 0.0f;
        const bool on = target > state.along;
        state.back = on;
        state.to = StopBehind(stops, state.along, on);
        return;
    }
    const float before = state.along;
    const bool stood = state.speed == 0.0f;
    state.speed = NextSpeed(mover, state, target, FreeWay(mover, stops, state.along, target), step);
    state.along = std::clamp(state.along + (state.speed * step), 0.0f, stops.back());
    const bool there = state.to.has_value() &&
                       std::abs(target - state.along) <= std::max(kArrived, 1e-6f * stops.back()) &&
                       std::abs(state.speed) <= kHardBrake * mover.acceleration * step;
    if (there) {
        state.along = target;
    }
    PutAt(world, entity, mover, state);
    if (state.along != before && physics.Crushed(Carried(world, entity)).IsValid()) {
        state.along = before;
        state.speed = 0.0f;
        PutAt(world, entity, mover, state);
        if (state.to.has_value()) {
            state.blocked = true;
            state.waited = 0.0f;
            events.push_back({MoverEvent::Kind::Blocked, entity, *state.to});
        }
        return;
    }
    if (stood && !there) {
        if (const std::optional<std::uint32_t> left = StandsAt(stops, before)) {
            events.push_back({MoverEvent::Kind::Left, entity, *left});
        }
    }
    if (there) {
        events.push_back({MoverEvent::Kind::Arrived, entity, *state.to});
        state.speed = 0.0f;
        state.to.reset();
        state.waited = 0.0f;
    }
}

} // namespace

math::Transform WorldPose(const ecs::World& world, ecs::Entity entity) {
    const ecs::LocalTransform* own = world.TryGet<ecs::LocalTransform>(entity);
    if (own == nullptr) {
        return {};
    }
    if (world.Parent(entity).IsNull()) {
        return *own;
    }
    glm::mat4 placement(1.0f);
    for (ecs::Entity current = entity; !current.IsNull(); current = world.Parent(current)) {
        if (const ecs::LocalTransform* local = world.TryGet<ecs::LocalTransform>(current)) {
            placement = math::ToMatrix(*local) * placement;
        }
    }
    return Pose(placement);
}

std::uint32_t StopCount(const Mover& mover) {
    return static_cast<std::uint32_t>(mover.stops.size() + 1);
}

std::vector<float> StopsAlong(const Mover& mover) {
    std::vector<float> along{0.0f};
    for (std::size_t index = 1; index <= mover.stops.size(); ++index) {
        const MoverStop from = StopOf(mover, index - 1);
        const MoverStop to = StopOf(mover, index);
        const float cosine = std::min(std::abs(glm::dot(glm::normalize(from.turn), glm::normalize(to.turn))), 1.0f);
        along.push_back(along.back() + std::max(glm::distance(from.offset, to.offset), 2.0f * std::acos(cosine)));
    }
    return along;
}

math::Transform MoverAt(const Mover& mover, const math::Transform& home, float along) {
    const std::vector<float> stops = StopsAlong(mover);
    std::size_t next = 1;
    while (next + 1 < stops.size() && stops[next] < along) {
        ++next;
    }
    MoverStop at;
    if (next < stops.size()) {
        const float length = stops[next] - stops[next - 1];
        const float share = length > 0.0f ? std::clamp((along - stops[next - 1]) / length, 0.0f, 1.0f) : 0.0f;
        const MoverStop from = StopOf(mover, next - 1);
        const MoverStop to = StopOf(mover, next);
        at.offset = glm::mix(from.offset, to.offset, share);
        at.turn = from.turn == to.turn ? from.turn : glm::slerp(from.turn, to.turn, share);
    }
    math::Transform transform = home;
    transform.translation += at.offset;
    transform.rotation = glm::normalize(home.rotation * at.turn);
    return transform;
}

std::optional<std::uint32_t> StopStoodAt(const Mover& mover, const MoverState& state) {
    return state.speed == 0.0f ? StandsAt(StopsAlong(mover), state.along) : std::nullopt;
}

std::optional<std::pair<glm::vec3, glm::vec3>> CarriedBounds(const ecs::World& world,
                                                             const physics::PhysicsWorld& physics, ecs::Entity mover) {
    std::optional<std::pair<glm::vec3, glm::vec3>> bounds;
    for (const physics::KinematicMove& move : Carried(world, mover)) {
        const auto [low, high] = physics.BodyBounds(move.body);
        bounds = bounds.has_value() ? std::pair(glm::min(bounds->first, low), glm::max(bounds->second, high))
                                    : std::pair(low, high);
    }
    return bounds;
}

void AddMover(ecs::World& world, ecs::Entity entity, const Mover& mover) {
    const math::Transform home = world.Get<ecs::LocalTransform>(entity);
    world.Add<Mover>(entity, mover);
    world.Add<MoverState>(entity, MoverState{.home = home});
    world.Add<BetweenSteps>(entity, BetweenSteps{home, home});
}

ecs::Entity MoverOf(const ecs::World& world, ecs::Entity entity) {
    while (!entity.IsNull() && !world.Has<Mover>(entity)) {
        entity = world.Parent(entity);
    }
    return entity;
}

bool SendMover(ecs::World& world, ecs::Entity entity, std::uint32_t stop) {
    const Mover* mover = entity.IsNull() ? nullptr : world.TryGet<Mover>(entity);
    MoverState* state = entity.IsNull() ? nullptr : world.TryGet<MoverState>(entity);
    if (mover == nullptr || state == nullptr || stop >= StopCount(*mover)) {
        return false;
    }
    state->halted = false;
    state->blocked = false;
    state->waited = 0.0f;
    if (state->speed == 0.0f && StandsAt(StopsAlong(*mover), state->along) == stop) {
        state->to.reset();
    } else {
        state->to = stop;
    }
    return true;
}

bool HaltMover(ecs::World& world, ecs::Entity entity) {
    MoverState* state = entity.IsNull() ? nullptr : world.TryGet<MoverState>(entity);
    if (state == nullptr) {
        return false;
    }
    state->to.reset();
    state->halted = true;
    state->blocked = false;
    state->waited = 0.0f;
    return true;
}

void PlaceMover(ecs::World& world, ecs::Entity entity, float along) {
    const Mover& mover = world.Get<Mover>(entity);
    MoverState& state = world.Get<MoverState>(entity);
    state = MoverState{.home = state.home, .along = std::clamp(along, 0.0f, StopsAlong(mover).back())};
    PutAt(world, entity, mover, state);
}

core::Result<void> AddCarriedMesh(ecs::World& world, physics::PhysicsWorld& physics, ecs::Entity entity,
                                  std::span<const glm::vec3> positions, std::span<const std::uint32_t> indices,
                                  std::string_view surface) {
    math::Transform pose = WorldPose(world, entity);
    // A body has no scale: its triangles take it.
    std::vector<glm::vec3> scaled(positions.begin(), positions.end());
    for (glm::vec3& position : scaled) {
        position *= pose.scale;
    }
    pose.scale = glm::vec3(1.0f);
    DAI_TRY_ASSIGN(physics::BodyId body, physics.AddKinematicMesh(scaled, indices, pose));
    world.Add<KinematicBody>(entity, body);
    world.Add<CarriedMesh>(
        entity,
        CarriedMesh{{positions.begin(), positions.end()}, {indices.begin(), indices.end()}, std::string(surface)});
    return {};
}

void UpdateMovers(ecs::World& world, const physics::PhysicsWorld& physics, float step,
                  std::vector<MoverEvent>& events) {
    std::vector<ecs::Entity> movers;
    world.Each<Mover, MoverState>([&movers](ecs::Entity entity, const Mover& /*mover*/, const MoverState& /*state*/) {
        movers.push_back(entity);
    });
    for (const ecs::Entity mover : movers) {
        MoveOne(world, physics, mover, step, events);
    }
}

} // namespace daidalos::scene
